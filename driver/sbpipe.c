#include <linux/module.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/fs.h>
#include <linux/poll.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/delay.h>
#define DEVICE_COUNT 2
#define DEVICE_NAME "sbpipe"
static unsigned int capacity = 4096;
module_param(capacity, uint, 0444);
#ifdef DEMO_FAULT
static bool faulty;
module_param(faulty, bool, 0444);
#endif
struct simplebuf_device {
	struct cdev cdev;
	dev_t devt;
	char *data, *tmp;
	unsigned int head, tail, count, writers;
	struct mutex lock;
	wait_queue_head_t rd, wr;
};
static struct simplebuf_device devices[DEVICE_COUNT];
static dev_t first_dev;
static struct class *sbclass;

static int sb_open(struct inode *inode, struct file *f)
{
	struct simplebuf_device *d = container_of(inode->i_cdev,
						struct simplebuf_device, cdev);
	f->private_data = d;
	if (f->f_mode & FMODE_WRITE) {
		mutex_lock(&d->lock);
		WRITE_ONCE(d->writers, d->writers + 1);
		mutex_unlock(&d->lock);
	}
	return stream_open(inode, f);
}

static int sb_release(struct inode *inode, struct file *f)
{
	struct simplebuf_device *d = f->private_data;

	if (f->f_mode & FMODE_WRITE) {
		mutex_lock(&d->lock);
		WRITE_ONCE(d->writers, d->writers - 1);
		mutex_unlock(&d->lock);
		wake_up_interruptible(&d->rd);
	}
	return 0;
}

static ssize_t sb_read(struct file *f, char __user *buf, size_t len, loff_t *pos)
{
	struct simplebuf_device *d = f->private_data;
	unsigned int n, a;
	int ret;

	if (!len)
		return 0;
	for (;;) {
		if (mutex_lock_interruptible(&d->lock))
			return -ERESTARTSYS;
		if (d->count)
			break;
		if (!d->writers) {
			mutex_unlock(&d->lock);
			return 0;
		}
#ifdef DEMO_FAULT
		/* Bounded negative control: writer cannot enter during this sleep. */
		if (faulty && !(f->f_flags & O_NONBLOCK))
			msleep(1600);
#endif
		mutex_unlock(&d->lock);
		if (f->f_flags & O_NONBLOCK)
			return -EAGAIN;
		ret = wait_event_interruptible(d->rd, READ_ONCE(d->count) ||
					       !READ_ONCE(d->writers));
		if (ret)
			return ret;
	}
	n = min_t(size_t, len, d->count);
	a = min(n, capacity - d->head);
	if (copy_to_user(buf, d->data + d->head, a) ||
	    (n > a && copy_to_user(buf + a, d->data, n - a))) {
		mutex_unlock(&d->lock);
		return -EFAULT;
	}
	d->head = (d->head + n) % capacity;
	WRITE_ONCE(d->count, d->count - n);
	mutex_unlock(&d->lock);
	wake_up_interruptible(&d->wr);
	return n;
}

static ssize_t sb_write(struct file *f, const char __user *buf, size_t len,
			loff_t *pos)
{
	struct simplebuf_device *d = f->private_data;
	unsigned int n, a, need = len <= 64 ? len : 1;
	int ret;

	if (!len)
		return 0;
	for (;;) {
		if (mutex_lock_interruptible(&d->lock))
			return -ERESTARTSYS;
		if (capacity - d->count >= need)
			break;
		mutex_unlock(&d->lock);
		if (f->f_flags & O_NONBLOCK)
			return -EAGAIN;
		ret = wait_event_interruptible(d->wr,
					capacity - READ_ONCE(d->count) >= need);
		if (ret)
			return ret;
	}
	n = min_t(size_t, len, capacity - d->count);
	if (copy_from_user(d->tmp, buf, n)) {
		mutex_unlock(&d->lock);
		return -EFAULT;
	}
	a = min(n, capacity - d->tail);
	memcpy(d->data + d->tail, d->tmp, a);
	memcpy(d->data, d->tmp + a, n - a);
	d->tail = (d->tail + n) % capacity;
	WRITE_ONCE(d->count, d->count + n);
	mutex_unlock(&d->lock);
	wake_up_interruptible(&d->rd);
	return n;
}

static __poll_t sb_poll(struct file *f, poll_table *pt)
{
	struct simplebuf_device *d = f->private_data;
	__poll_t mask = 0;

	poll_wait(f, &d->rd, pt);
	poll_wait(f, &d->wr, pt);
	mutex_lock(&d->lock);
	if (d->count)
		mask |= EPOLLIN | EPOLLRDNORM;
	if (d->count < capacity)
		mask |= EPOLLOUT | EPOLLWRNORM;
	if (!d->writers)
		mask |= EPOLLHUP;
	mutex_unlock(&d->lock);
	return mask;
}

static const struct file_operations simplebuf_fops = {
	.owner = THIS_MODULE,
	.open = sb_open, .release = sb_release,
	.read = sb_read, .write = sb_write, .poll = sb_poll,
};

static void cleanup_devices(int nr)
{
	while (nr--) {
		struct simplebuf_device *d = &devices[nr];

		device_destroy(sbclass, d->devt);
		cdev_del(&d->cdev);
		kvfree(d->data);
	}
	class_destroy(sbclass);
	unregister_chrdev_region(first_dev, DEVICE_COUNT);
}

static int __init sb_init(void)
{
	int i, ret;

	if (capacity < 64 || capacity > INT_MAX)
		return -EINVAL;
	ret = alloc_chrdev_region(&first_dev, 0, DEVICE_COUNT, DEVICE_NAME);
	if (ret)
		return ret;
	sbclass = class_create(DEVICE_NAME);
	if (IS_ERR(sbclass)) {
		unregister_chrdev_region(first_dev, DEVICE_COUNT);
		return PTR_ERR(sbclass);
	}
	for (i = 0; i < DEVICE_COUNT; i++) {
		struct simplebuf_device *d = &devices[i];
		struct device *node;

		d->devt = MKDEV(MAJOR(first_dev), i);
		d->data = kvmalloc(2UL * capacity, GFP_KERNEL);
		if (!d->data) {
			ret = -ENOMEM;
			goto fail;
		}
		d->tmp = d->data + capacity;
		mutex_init(&d->lock);
		init_waitqueue_head(&d->rd);
		init_waitqueue_head(&d->wr);
		cdev_init(&d->cdev, &simplebuf_fops);
		d->cdev.owner = THIS_MODULE;
		ret = cdev_add(&d->cdev, d->devt, 1);
		if (ret) {
			kvfree(d->data);
			goto fail;
		}
		node = device_create(sbclass, NULL, d->devt, NULL, "sbpipe%d", i);
		if (IS_ERR(node)) {
			ret = PTR_ERR(node);
			cdev_del(&d->cdev);
			kvfree(d->data);
			goto fail;
		}
	}
	pr_info("sbpipe: major=%u capacity=%u devices=2\n", MAJOR(first_dev), capacity);
	return 0;
fail:
	cleanup_devices(i);
	return ret;
}
static void __exit sb_exit(void)
{
	cleanup_devices(DEVICE_COUNT);
	pr_info("sbpipe: unloaded\n");
}
module_init(sb_init);
module_exit(sb_exit);
MODULE_LICENSE("GPL");
MODULE_AUTHOR("Luu Tien Thinh");
MODULE_DESCRIPTION("Two independent FIFO character devices with atomic small writes");
