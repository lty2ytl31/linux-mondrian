// SPDX-License-Identifier: GPL-2.0-only
/*
 * Virtual IIO sensor bridge for Qualcomm SLPI sensors on Xiaomi Redmi K60 (mondrian).
 *
 * Exposes standard Linux IIO devices (accel, gyro, mag, ambient light) under
 * /sys/bus/iio/devices/iio:device* with KFIFO buffers (creating /dev/iio:device*),
 * fed on-demand from mondrian-sensor-proxy over /dev/mondrian-slpi-iio so SLPI
 * streams stay powered down whenever no userspace consumer is reading them.
 */

#include <linux/atomic.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/iio/buffer.h>
#include <linux/iio/iio.h>
#include <linux/iio/kfifo_buf.h>
#include <linux/jiffies.h>
#include <linux/miscdevice.h>
#include <linux/mod_devicetable.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/platform_device.h>
#include <linux/poll.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/wait.h>
#include <linux/workqueue.h>

#define MONDRIAN_IIO_IDLE_MS 2500
#define MONDRIAN_IIO_FIRST_READ_TIMEOUT_MS 250

enum mondrian_sensor_id {
	MONDRIAN_SENS_ACCEL = 0,
	MONDRIAN_SENS_GYRO  = 1,
	MONDRIAN_SENS_MAG   = 2,
	MONDRIAN_SENS_ALS   = 3,
	MONDRIAN_SENS_COUNT = 4,
};

struct mondrian_iio_sample {
	__u32 sensor_id;
	__s32 val[3];
};

struct mondrian_sensor_dev {
	struct mondrian_iio_hub *hub;
	enum mondrian_sensor_id id;
	struct iio_dev *indio_dev;
	s32 val[3];
	u32 seq;
	unsigned long last_read_jiffies;
	bool sysfs_active;
	bool buf_active;
};

struct mondrian_iio_hub {
	struct platform_device *pdev;
	struct mutex lock;
	wait_queue_head_t ctrl_wq;
	wait_queue_head_t sample_wq;
	struct delayed_work idle_work;
	u32 active_mask;
	struct mondrian_sensor_dev sensors[MONDRIAN_SENS_COUNT];
	struct miscdevice miscdev;
};

struct mondrian_ctrl_fd {
	u32 last_mask;
	bool sent_initial;
};

static struct mondrian_iio_hub *g_hub;

static void mondrian_update_mask_locked(struct mondrian_iio_hub *hub)
{
	u32 mask = 0;
	int i;

	for (i = 0; i < MONDRIAN_SENS_COUNT; i++) {
		if (hub->sensors[i].sysfs_active || hub->sensors[i].buf_active)
			mask |= BIT(i);
	}
	if (mask != hub->active_mask) {
		hub->active_mask = mask;
		wake_up_interruptible(&hub->ctrl_wq);
	}
}

static void mondrian_idle_work_fn(struct work_struct *work)
{
	struct mondrian_iio_hub *hub =
		container_of(work, struct mondrian_iio_hub, idle_work.work);
	unsigned long now = jiffies;
	unsigned long timeout = msecs_to_jiffies(MONDRIAN_IIO_IDLE_MS);
	bool any_sysfs = false;
	int i;

	mutex_lock(&hub->lock);
	for (i = 0; i < MONDRIAN_SENS_COUNT; i++) {
		struct mondrian_sensor_dev *s = &hub->sensors[i];

		if (!s->sysfs_active)
			continue;
		if (time_after_eq(now, s->last_read_jiffies + timeout))
			s->sysfs_active = false;
		else
			any_sysfs = true;
	}
	mondrian_update_mask_locked(hub);
	mutex_unlock(&hub->lock);

	if (any_sysfs)
		schedule_delayed_work(&hub->idle_work, msecs_to_jiffies(1000));
}

static void mondrian_touch_sensor(struct mondrian_sensor_dev *s)
{
	struct mondrian_iio_hub *hub = s->hub;
	bool newly_active = false;
	u32 prev_seq;

	mutex_lock(&hub->lock);
	prev_seq = s->seq;
	s->last_read_jiffies = jiffies;
	if (!s->sysfs_active && !s->buf_active)
		newly_active = true;
	s->sysfs_active = true;
	mondrian_update_mask_locked(hub);
	mutex_unlock(&hub->lock);

	schedule_delayed_work(&hub->idle_work, msecs_to_jiffies(1000));

	if (newly_active) {
		wait_event_interruptible_timeout(
			hub->sample_wq,
			READ_ONCE(s->seq) != prev_seq,
			msecs_to_jiffies(MONDRIAN_IIO_FIRST_READ_TIMEOUT_MS));
	}
}

static int mondrian_read_raw(struct iio_dev *indio_dev,
			     struct iio_chan_spec const *chan,
			     int *val, int *val2, long mask)
{
	struct mondrian_sensor_dev **priv = iio_priv(indio_dev);
	struct mondrian_sensor_dev *s = *priv;
	struct mondrian_iio_hub *hub = s->hub;

	switch (mask) {
	case IIO_CHAN_INFO_RAW:
		if (chan->scan_index < 0 || chan->scan_index > 2)
			return -EINVAL;
		mondrian_touch_sensor(s);
		mutex_lock(&hub->lock);
		*val = s->val[chan->scan_index];
		mutex_unlock(&hub->lock);
		return IIO_VAL_INT;

	case IIO_CHAN_INFO_PROCESSED:
		if (s->id != MONDRIAN_SENS_ALS)
			return -EINVAL;
		mondrian_touch_sensor(s);
		mutex_lock(&hub->lock);
		/* val[0] holds millilux */
		*val = s->val[0] / 1000;
		*val2 = (s->val[0] % 1000) * 1000;
		if (*val2 < 0)
			*val2 = 0;
		mutex_unlock(&hub->lock);
		return IIO_VAL_INT_PLUS_MICRO;

	case IIO_CHAN_INFO_SCALE:
		switch (s->id) {
		case MONDRIAN_SENS_ACCEL:
			/* 1 raw = 0.0001 m/s^2 */
			*val = 0;
			*val2 = 100;
			return IIO_VAL_INT_PLUS_MICRO;
		case MONDRIAN_SENS_GYRO:
			/* 1 raw = 0.00001 rad/s */
			*val = 0;
			*val2 = 10;
			return IIO_VAL_INT_PLUS_MICRO;
		case MONDRIAN_SENS_MAG:
			/* 1 raw = 0.00001 Gauss (= 0.001 uT) */
			*val = 0;
			*val2 = 10;
			return IIO_VAL_INT_PLUS_MICRO;
		default:
			return -EINVAL;
		}

	case IIO_CHAN_INFO_OFFSET:
		*val = 0;
		return IIO_VAL_INT;

	case IIO_CHAN_INFO_SAMP_FREQ:
		switch (s->id) {
		case MONDRIAN_SENS_ACCEL:
		case MONDRIAN_SENS_GYRO:
			*val = 50;
			return IIO_VAL_INT;
		case MONDRIAN_SENS_MAG:
			*val = 20;
			return IIO_VAL_INT;
		default:
			return -EINVAL;
		}
	}

	return -EINVAL;
}

static const struct iio_info mondrian_iio_info = {
	.read_raw = mondrian_read_raw,
};

static int mondrian_buf_postenable(struct iio_dev *indio_dev)
{
	struct mondrian_sensor_dev **priv = iio_priv(indio_dev);
	struct mondrian_sensor_dev *s = *priv;
	struct mondrian_iio_hub *hub = s->hub;

	mutex_lock(&hub->lock);
	s->buf_active = true;
	mondrian_update_mask_locked(hub);
	mutex_unlock(&hub->lock);
	return 0;
}

static int mondrian_buf_predisable(struct iio_dev *indio_dev)
{
	struct mondrian_sensor_dev **priv = iio_priv(indio_dev);
	struct mondrian_sensor_dev *s = *priv;
	struct mondrian_iio_hub *hub = s->hub;

	mutex_lock(&hub->lock);
	s->buf_active = false;
	mondrian_update_mask_locked(hub);
	mutex_unlock(&hub->lock);
	return 0;
}

static const struct iio_buffer_setup_ops mondrian_buf_ops = {
	.postenable = mondrian_buf_postenable,
	.predisable = mondrian_buf_predisable,
};

#define MONDRIAN_3AXIS_CHAN(_type, _axis, _idx) { \
	.type = (_type), \
	.modified = 1, \
	.channel2 = IIO_MOD_##_axis, \
	.info_mask_separate = BIT(IIO_CHAN_INFO_RAW), \
	.info_mask_shared_by_type = BIT(IIO_CHAN_INFO_SCALE) | \
				    BIT(IIO_CHAN_INFO_OFFSET) | \
				    BIT(IIO_CHAN_INFO_SAMP_FREQ), \
	.scan_index = (_idx), \
	.scan_type = { \
		.sign = 's', \
		.realbits = 32, \
		.storagebits = 32, \
		.endianness = IIO_CPU, \
	}, \
}

static const struct iio_chan_spec mondrian_accel_channels[] = {
	MONDRIAN_3AXIS_CHAN(IIO_ACCEL, X, 0),
	MONDRIAN_3AXIS_CHAN(IIO_ACCEL, Y, 1),
	MONDRIAN_3AXIS_CHAN(IIO_ACCEL, Z, 2),
	IIO_CHAN_SOFT_TIMESTAMP(3),
};

static const struct iio_chan_spec mondrian_gyro_channels[] = {
	MONDRIAN_3AXIS_CHAN(IIO_ANGL_VEL, X, 0),
	MONDRIAN_3AXIS_CHAN(IIO_ANGL_VEL, Y, 1),
	MONDRIAN_3AXIS_CHAN(IIO_ANGL_VEL, Z, 2),
	IIO_CHAN_SOFT_TIMESTAMP(3),
};

static const struct iio_chan_spec mondrian_mag_channels[] = {
	MONDRIAN_3AXIS_CHAN(IIO_MAGN, X, 0),
	MONDRIAN_3AXIS_CHAN(IIO_MAGN, Y, 1),
	MONDRIAN_3AXIS_CHAN(IIO_MAGN, Z, 2),
	IIO_CHAN_SOFT_TIMESTAMP(3),
};

static const struct iio_chan_spec mondrian_als_channels[] = {
	{
		.type = IIO_LIGHT,
		.info_mask_separate = BIT(IIO_CHAN_INFO_PROCESSED),
		.scan_index = 0,
		.scan_type = {
			.sign = 's',
			.realbits = 32,
			.storagebits = 32,
			.endianness = IIO_CPU,
		},
	},
	IIO_CHAN_SOFT_TIMESTAMP(1),
};

static int mondrian_ctrl_open(struct inode *inode, struct file *file)
{
	struct mondrian_ctrl_fd *cfd;

	cfd = kzalloc(sizeof(*cfd), GFP_KERNEL);
	if (!cfd)
		return -ENOMEM;
	file->private_data = cfd;
	return 0;
}

static int mondrian_ctrl_release(struct inode *inode, struct file *file)
{
	kfree(file->private_data);
	return 0;
}

static ssize_t mondrian_ctrl_read(struct file *file, char __user *buf,
				  size_t count, loff_t *ppos)
{
	struct mondrian_ctrl_fd *cfd = file->private_data;
	struct mondrian_iio_hub *hub = g_hub;
	u32 mask;

	if (!hub)
		return -ENODEV;
	if (count < sizeof(mask))
		return -EINVAL;

	if (!(file->f_flags & O_NONBLOCK)) {
		int ret = wait_event_interruptible(
			hub->ctrl_wq,
			!cfd->sent_initial || READ_ONCE(hub->active_mask) != cfd->last_mask);
		if (ret)
			return ret;
	}

	mutex_lock(&hub->lock);
	mask = hub->active_mask;
	mutex_unlock(&hub->lock);

	if (copy_to_user(buf, &mask, sizeof(mask)))
		return -EFAULT;

	cfd->last_mask = mask;
	cfd->sent_initial = true;
	return sizeof(mask);
}

static __poll_t mondrian_ctrl_poll(struct file *file, poll_table *wait)
{
	struct mondrian_ctrl_fd *cfd = file->private_data;
	struct mondrian_iio_hub *hub = g_hub;

	if (!hub)
		return EPOLLERR;
	poll_wait(file, &hub->ctrl_wq, wait);
	if (!cfd->sent_initial || READ_ONCE(hub->active_mask) != cfd->last_mask)
		return EPOLLIN | EPOLLRDNORM;
	return 0;
}

static ssize_t mondrian_ctrl_write(struct file *file, const char __user *buf,
				   size_t count, loff_t *ppos)
{
	struct mondrian_iio_hub *hub = g_hub;
	struct mondrian_iio_sample sample;
	struct mondrian_sensor_dev *s;
	struct {
		s32 ch[3];
		s64 ts __aligned(8);
	} scan3;
	struct {
		s32 ch[1];
		s64 ts __aligned(8);
	} scan1;

	if (!hub)
		return -ENODEV;
	if (count < sizeof(sample))
		return -EINVAL;
	if (copy_from_user(&sample, buf, sizeof(sample)))
		return -EFAULT;
	if (sample.sensor_id >= MONDRIAN_SENS_COUNT)
		return -EINVAL;

	s = &hub->sensors[sample.sensor_id];
	mutex_lock(&hub->lock);
	s->val[0] = sample.val[0];
	s->val[1] = sample.val[1];
	s->val[2] = sample.val[2];
	WRITE_ONCE(s->seq, s->seq + 1);
	mutex_unlock(&hub->lock);

	wake_up_interruptible(&hub->sample_wq);

	if (iio_buffer_enabled(s->indio_dev)) {
		s64 ts = iio_get_time_ns(s->indio_dev);

		if (s->id == MONDRIAN_SENS_ALS) {
			scan1.ch[0] = sample.val[0];
			scan1.ts = ts;
			iio_push_to_buffers_with_timestamp(s->indio_dev, &scan1, ts);
		} else {
			scan3.ch[0] = sample.val[0];
			scan3.ch[1] = sample.val[1];
			scan3.ch[2] = sample.val[2];
			scan3.ts = ts;
			iio_push_to_buffers_with_timestamp(s->indio_dev, &scan3, ts);
		}
	}

	return sizeof(sample);
}

static const struct file_operations mondrian_ctrl_fops = {
	.owner   = THIS_MODULE,
	.open    = mondrian_ctrl_open,
	.release = mondrian_ctrl_release,
	.read    = mondrian_ctrl_read,
	.write   = mondrian_ctrl_write,
	.poll    = mondrian_ctrl_poll,
};

static int mondrian_register_one(struct mondrian_iio_hub *hub,
				 enum mondrian_sensor_id id,
				 const char *name,
				 const struct iio_chan_spec *chans,
				 int nchans)
{
	struct device *dev = &hub->pdev->dev;
	struct iio_dev *indio_dev;
	struct mondrian_sensor_dev *s = &hub->sensors[id];
	struct mondrian_sensor_dev **priv;
	int ret;

	indio_dev = devm_iio_device_alloc(dev, sizeof(*priv));
	if (!indio_dev)
		return -ENOMEM;

	priv = iio_priv(indio_dev);
	*priv = s;

	s->hub = hub;
	s->id = id;
	s->indio_dev = indio_dev;

	indio_dev->name = name;
	indio_dev->info = &mondrian_iio_info;
	indio_dev->modes = INDIO_DIRECT_MODE;
	indio_dev->channels = chans;
	indio_dev->num_channels = nchans;

	ret = devm_iio_kfifo_buffer_setup(dev, indio_dev, &mondrian_buf_ops);
	if (ret)
		return ret;

	return devm_iio_device_register(dev, indio_dev);
}

static int mondrian_iio_probe(struct platform_device *pdev)
{
	struct mondrian_iio_hub *hub;
	int ret;

	hub = devm_kzalloc(&pdev->dev, sizeof(*hub), GFP_KERNEL);
	if (!hub)
		return -ENOMEM;

	hub->pdev = pdev;
	mutex_init(&hub->lock);
	init_waitqueue_head(&hub->ctrl_wq);
	init_waitqueue_head(&hub->sample_wq);
	INIT_DELAYED_WORK(&hub->idle_work, mondrian_idle_work_fn);
	g_hub = hub;
	platform_set_drvdata(pdev, hub);

	ret = mondrian_register_one(hub, MONDRIAN_SENS_ACCEL, "mondrian-accel",
				    mondrian_accel_channels, ARRAY_SIZE(mondrian_accel_channels));
	if (ret)
		return ret;
	ret = mondrian_register_one(hub, MONDRIAN_SENS_GYRO, "mondrian-gyro",
				    mondrian_gyro_channels, ARRAY_SIZE(mondrian_gyro_channels));
	if (ret)
		return ret;
	ret = mondrian_register_one(hub, MONDRIAN_SENS_MAG, "mondrian-mag",
				    mondrian_mag_channels, ARRAY_SIZE(mondrian_mag_channels));
	if (ret)
		return ret;
	ret = mondrian_register_one(hub, MONDRIAN_SENS_ALS, "mondrian-als",
				    mondrian_als_channels, ARRAY_SIZE(mondrian_als_channels));
	if (ret)
		return ret;

	hub->miscdev.minor = MISC_DYNAMIC_MINOR;
	hub->miscdev.name = "mondrian-slpi-iio";
	hub->miscdev.fops = &mondrian_ctrl_fops;
	hub->miscdev.mode = 0600;
	ret = misc_register(&hub->miscdev);
	if (ret)
		return ret;

	dev_info(&pdev->dev, "registered 4 SLPI IIO bridge sensors (accel, gyro, mag, als)\n");
	return 0;
}

static void mondrian_iio_remove(struct platform_device *pdev)
{
	struct mondrian_iio_hub *hub = platform_get_drvdata(pdev);

	cancel_delayed_work_sync(&hub->idle_work);
	misc_deregister(&hub->miscdev);
	g_hub = NULL;
}

static const struct of_device_id mondrian_iio_of_match[] = {
	{ .compatible = "xiaomi,mondrian-slpi-iio" },
	{ }
};
MODULE_DEVICE_TABLE(of, mondrian_iio_of_match);

static struct platform_driver mondrian_iio_driver = {
	.driver = {
		.name = "mondrian-slpi-iio",
		.of_match_table = mondrian_iio_of_match,
	},
	.probe = mondrian_iio_probe,
	.remove = mondrian_iio_remove,
};
module_platform_driver(mondrian_iio_driver);

MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("SLPI to Linux IIO sensor bridge for Xiaomi Redmi K60 (mondrian)");
