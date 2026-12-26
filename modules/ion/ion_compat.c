// SPDX-License-Identifier: GPL-2.0-only
/*
 * ion_compat.c - minimal ION compatibility layer over dma-buf.
 *
 * The L420x UOS kernel (5.10.97-arm64-desktop-full) has
 * CONFIG_DMA_SHARED_BUFFER but neither CONFIG_ION nor CONFIG_DMABUF_HEAPS.
 * The OpenHarmony libdmabufheap.z.so expects the ION ioctl ABI at /dev/ion.
 * This module implements a small ION device on top of the exported
 * dma_buf_* symbols and provides system, system-uncached and dma heaps.
 *
 * Supported ioctls: ALLOC / FREE / MAP / SHARE / IMPORT / SYNC /
 * HEAP_QUERY / CUSTOM(HEAP_QUERY).
 *
 * This is an optional bring-up module, not a replacement for the upstream
 * ION subsystem. It is not required by the current DRM dumb-buffer path.
 */
#include <linux/version.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/file.h>
#include <linux/miscdevice.h>
#include <linux/slab.h>
#include <linux/mm.h>
#include <linux/list.h>
#include <linux/scatterlist.h>
#include <linux/dma-mapping.h>
#include <linux/dma-buf.h>
#include <linux/idr.h>
#include <linux/uaccess.h>
#include <linux/vmalloc.h>
#include <linux/pfn.h>
#include <asm/pgtable.h>
#ifdef CONFIG_COMPAT
#include <linux/compat.h>
#endif

#define ION_IOC_MAGIC 'I'

typedef int ion_user_handle_t;

struct ion_allocation_data {
	__u64 len;		/* +0  */
	__u32 heap_id_mask;	/* +8  ION v4 ABI; older ABI used align here */
	__u32 flags;		/* +12 */
	__u32 fd;		/* +16 output: allocated dma-buf fd */
	__u32 unused;		/* +20 legacy handle, unused in v4 */
};

struct ion_fd_data {
	ion_user_handle_t handle;
	int fd;
};

struct ion_handle_data {
	ion_user_handle_t handle;
};

struct ion_custom_data {
	unsigned int cmd;
	unsigned long arg;
};

#ifdef CONFIG_COMPAT
struct compat_ion_custom_data {
	compat_uint_t cmd;
	compat_ulong_t arg;
};
#endif

struct ion_heap_data {
	char name[32];
	__u32 type;
	__u32 heap_id;
	__u32 reserved0;
	__u32 reserved1;
	__u32 reserved2;
};

struct ion_heap_query {
	__u32 cnt;
	__u32 reserved0;
	__aligned_u64 heaps;
	__u32 reserved1;
	__u32 reserved2;
};

#define ION_IOC_ALLOC		_IOWR(ION_IOC_MAGIC, 0, struct ion_allocation_data)
#define ION_IOC_FREE		_IOWR(ION_IOC_MAGIC, 1, struct ion_handle_data)
#define ION_IOC_MAP		_IOWR(ION_IOC_MAGIC, 2, struct ion_fd_data)
#define ION_IOC_SHARE		_IOWR(ION_IOC_MAGIC, 4, struct ion_fd_data)
#define ION_IOC_IMPORT		_IOWR(ION_IOC_MAGIC, 5, struct ion_fd_data)
#define ION_IOC_CUSTOM		_IOWR(ION_IOC_MAGIC, 6, struct ion_custom_data)
#define ION_IOC_SYNC		_IOWR(ION_IOC_MAGIC, 7, struct ion_fd_data)
#define ION_IOC_HEAP_QUERY	_IOWR(ION_IOC_MAGIC, 8, struct ion_heap_query)

#ifdef CONFIG_COMPAT
#define COMPAT_ION_IOC_CUSTOM	\
	_IOWR(ION_IOC_MAGIC, 6, struct compat_ion_custom_data)
#endif

/* Matches upstream Linux v5.10.97 drivers/staging/android/uapi/ion.h */
enum ion_heap_type {
	ION_HEAP_TYPE_SYSTEM		= 0,
	ION_HEAP_TYPE_SYSTEM_CONTIG	= 1,
	ION_HEAP_TYPE_CARVEOUT		= 2,
	ION_HEAP_TYPE_CHUNK		= 3,
	ION_HEAP_TYPE_DMA		= 4,
	ION_HEAP_TYPE_CUSTOM		= 5,
};

#define ION_MAX_ALLOC_SIZE	(256ULL << 20)

/* ---- heap definitions ---- */
struct ion_heap_desc {
	const char *name;
	unsigned int type;
	bool uncached;
};

/*
 * Order heaps so legacy callers passing BIT(ION_HEAP_TYPE_SYSTEM) (bit 0) hit
 * ion-system and callers passing BIT(ION_HEAP_TYPE_DMA) (bit 4) hit ion-dma,
 * while ION_IOC_HEAP_QUERY still reports heap_id == array index.
 */
static const struct ion_heap_desc ion_heaps[] = {
	{ "ion-system",          ION_HEAP_TYPE_SYSTEM, false },
	{ "ion-system-uncached", ION_HEAP_TYPE_SYSTEM, true  },
	{ "system",              ION_HEAP_TYPE_SYSTEM, false },
	{ "system-uncached",     ION_HEAP_TYPE_SYSTEM, true  },
	{ "ion-dma",             ION_HEAP_TYPE_DMA,    false },
};
#define ION_HEAP_COUNT ARRAY_SIZE(ion_heaps)

/* ---- per-attachment mapping ---- */
struct ion_attachment {
	struct device *dev;
	struct sg_table *sgt;
	struct list_head list;
	bool mapped;
	enum dma_data_direction dir;
};

/* ---- buffer ---- */
struct ion_buffer {
	struct page **pages;	/* array of individual order-0 pages */
	unsigned int n_pages;
	size_t len;
	bool uncached;
	struct mutex lock;	/* protects attachments and mapped state */
	struct list_head attachments;
};

/* ---- per-fd client and handle ---- */
struct ion_client {
	struct idr handles;
	struct mutex lock;	/* protects handles idr and handle publication */
};

struct ion_handle {
	int id;
	struct dma_buf *dmabuf;
};

static int ion_open(struct inode *inode, struct file *file)
{
	struct ion_client *client;

	client = kzalloc(sizeof(*client), GFP_KERNEL);
	if (!client)
		return -ENOMEM;

	idr_init(&client->handles);
	mutex_init(&client->lock);
	file->private_data = client;
	return 0;
}

static int ion_file_release(struct inode *inode, struct file *file)
{
	struct ion_client *client = file->private_data;
	struct ion_handle *h;
	int id = 0;

	if (!client)
		return 0;

	/* No ioctl can race with .release(), but clean up without wrap risk. */
	while ((h = idr_get_next(&client->handles, &id)) != NULL) {
		idr_remove(&client->handles, id);
		dma_buf_put(h->dmabuf);
		kfree(h);
	}
	idr_destroy(&client->handles);
	mutex_destroy(&client->lock);
	kfree(client);
	file->private_data = NULL;
	return 0;
}

/*
 * Write-combine mapping note for ARM64:
 * Pages are allocated via alloc_pages(__GFP_ZERO) through the cacheable linear
 * map. Attached non-coherent devices are synchronized via dma_map_sgtable(),
 * dma_unmap_sgtable(), and dma_sync_sgtable_for_{cpu,device}() without relying
 * on unexported architecture-private cache flush symbols.
 */
static int ion_mmap(struct dma_buf *dmabuf, struct vm_area_struct *vma)
{
	struct ion_buffer *buf = dmabuf->priv;
	unsigned long size = vma->vm_end - vma->vm_start;
	unsigned long off = vma->vm_pgoff;
	unsigned long n, i;
	pgprot_t prot;
	int ret;

	if (!size || (size & ~PAGE_MASK))
		return -EINVAL;
	if (off >= buf->n_pages)
		return -EINVAL;

	n = size >> PAGE_SHIFT;
	if (n > buf->n_pages - off)
		return -EINVAL;

	prot = vma->vm_page_prot;
	if (buf->uncached)
		prot = pgprot_writecombine(prot);

	for (i = 0; i < n; i++) {
		ret = remap_pfn_range(vma, vma->vm_start + (i << PAGE_SHIFT),
				      page_to_pfn(buf->pages[off + i]),
				      PAGE_SIZE, prot);
		if (ret)
			return ret;
	}
	return 0;
}

static int ion_dma_buf_attach(struct dma_buf *dmabuf,
			      struct dma_buf_attachment *attach)
{
	struct ion_buffer *buf = dmabuf->priv;
	struct ion_attachment *a;
	int ret;

	a = kzalloc(sizeof(*a), GFP_KERNEL);
	if (!a)
		return -ENOMEM;

	a->sgt = kzalloc(sizeof(*a->sgt), GFP_KERNEL);
	if (!a->sgt) {
		kfree(a);
		return -ENOMEM;
	}

	ret = sg_alloc_table_from_pages(a->sgt, buf->pages, buf->n_pages,
					0, buf->len, GFP_KERNEL);
	if (ret) {
		kfree(a->sgt);
		kfree(a);
		return ret;
	}

	a->dev = attach->dev;
	a->mapped = false;
	a->dir = DMA_NONE;
	INIT_LIST_HEAD(&a->list);

	mutex_lock(&buf->lock);
	list_add(&a->list, &buf->attachments);
	mutex_unlock(&buf->lock);

	attach->priv = a;
	return 0;
}

static void ion_dma_buf_detach(struct dma_buf *dmabuf,
			       struct dma_buf_attachment *attach)
{
	struct ion_buffer *buf = dmabuf->priv;
	struct ion_attachment *a = attach->priv;
	enum dma_data_direction dir;
	bool was_mapped;

	if (!a)
		return;

	mutex_lock(&buf->lock);
	list_del(&a->list);
	was_mapped = a->mapped;
	dir = a->dir;
	a->mapped = false;
	a->dir = DMA_NONE;
	mutex_unlock(&buf->lock);

	if (was_mapped) {
		WARN_ON_ONCE(1);
		dma_unmap_sgtable(a->dev, a->sgt, dir, 0);
	}
	sg_free_table(a->sgt);
	kfree(a->sgt);
	kfree(a);
	attach->priv = NULL;
}

static struct sg_table *ion_map_dma_buf(struct dma_buf_attachment *attach,
					enum dma_data_direction dir)
{
	struct ion_buffer *buf = attach->dmabuf->priv;
	struct ion_attachment *a = attach->priv;
	int ret;

	if (!a || !a->sgt)
		return ERR_PTR(-EINVAL);

	/*
	 * dma_map_sgtable() passes orig_nents, stores the merged count in
	 * sgt->nents, and performs CPU cache synchronization (attrs = 0).
	 */
	ret = dma_map_sgtable(attach->dev, a->sgt, dir, 0);
	if (ret)
		return ERR_PTR(ret);

	mutex_lock(&buf->lock);
	a->mapped = true;
	a->dir = dir;
	mutex_unlock(&buf->lock);

	return a->sgt;
}

static void ion_unmap_dma_buf(struct dma_buf_attachment *attach,
			      struct sg_table *sgt,
			      enum dma_data_direction dir)
{
	struct ion_buffer *buf = attach->dmabuf->priv;
	struct ion_attachment *a = attach->priv;

	if (!a || !sgt)
		return;

	mutex_lock(&buf->lock);
	a->mapped = false;
	a->dir = DMA_NONE;
	mutex_unlock(&buf->lock);

	/* dma_unmap_sgtable() always uses sgt->orig_nents. */
	dma_unmap_sgtable(attach->dev, sgt, dir, 0);
}

static void ion_dma_buf_release(struct dma_buf *dmabuf)
{
	struct ion_buffer *buf = dmabuf->priv;
	struct ion_attachment *a, *tmp;
	unsigned int i;

	if (!buf)
		return;

	list_for_each_entry_safe(a, tmp, &buf->attachments, list) {
		WARN_ON_ONCE(1);
		list_del(&a->list);
		if (a->mapped)
			dma_unmap_sgtable(a->dev, a->sgt, a->dir, 0);
		sg_free_table(a->sgt);
		kfree(a->sgt);
		kfree(a);
	}

	for (i = 0; i < buf->n_pages; i++)
		__free_pages(buf->pages[i], 0);
	kvfree(buf->pages);
	mutex_destroy(&buf->lock);
	kfree(buf);
}

static int ion_begin_cpu_access(struct dma_buf *dmabuf,
				enum dma_data_direction dir)
{
	struct ion_buffer *buf = dmabuf->priv;
	struct ion_attachment *a;

	if (!buf)
		return -EINVAL;

	mutex_lock(&buf->lock);
	list_for_each_entry(a, &buf->attachments, list) {
		if (a->mapped && a->dev && a->sgt)
			dma_sync_sgtable_for_cpu(a->dev, a->sgt, dir);
	}
	mutex_unlock(&buf->lock);
	return 0;
}

static int ion_end_cpu_access(struct dma_buf *dmabuf,
			      enum dma_data_direction dir)
{
	struct ion_buffer *buf = dmabuf->priv;
	struct ion_attachment *a;

	if (!buf)
		return -EINVAL;

	mutex_lock(&buf->lock);
	list_for_each_entry(a, &buf->attachments, list) {
		if (a->mapped && a->dev && a->sgt)
			dma_sync_sgtable_for_device(a->dev, a->sgt, dir);
	}
	mutex_unlock(&buf->lock);
	return 0;
}

static const struct dma_buf_ops ion_dma_buf_ops = {
	.attach			= ion_dma_buf_attach,
	.detach			= ion_dma_buf_detach,
	.map_dma_buf		= ion_map_dma_buf,
	.unmap_dma_buf		= ion_unmap_dma_buf,
	.release		= ion_dma_buf_release,
	.begin_cpu_access	= ion_begin_cpu_access,
	.end_cpu_access		= ion_end_cpu_access,
	.mmap			= ion_mmap,
};

/* ---- allocation ---- */
static struct dma_buf *ion_alloc_buffer(size_t len, unsigned int heap_mask)
{
	struct ion_buffer *buf;
	struct dma_buf_export_info exp_info = { };
	struct dma_buf *dmabuf;
	gfp_t gfp = GFP_KERNEL | __GFP_ZERO | __GFP_NOWARN;
	unsigned int n_pages = (unsigned int)(len >> PAGE_SHIFT);
	unsigned int i;
	bool uncached = false;

	for (i = 0; i < ION_HEAP_COUNT; i++) {
		if (heap_mask & BIT(i)) {
			uncached = ion_heaps[i].uncached;
			break;
		}
	}

	buf = kzalloc(sizeof(*buf), GFP_KERNEL);
	if (!buf)
		return ERR_PTR(-ENOMEM);

	buf->len = len;
	buf->uncached = uncached;
	buf->n_pages = n_pages;
	mutex_init(&buf->lock);
	INIT_LIST_HEAD(&buf->attachments);

	buf->pages = kvmalloc_array(n_pages, sizeof(struct page *), GFP_KERNEL);
	if (!buf->pages) {
		mutex_destroy(&buf->lock);
		kfree(buf);
		return ERR_PTR(-ENOMEM);
	}

	for (i = 0; i < n_pages; i++) {
		buf->pages[i] = alloc_pages(gfp, 0);
		if (!buf->pages[i]) {
			while (i--)
				__free_pages(buf->pages[i], 0);
			kvfree(buf->pages);
			mutex_destroy(&buf->lock);
			kfree(buf);
			return ERR_PTR(-ENOMEM);
		}
	}

	exp_info.exp_name = "ion-compat";
	exp_info.owner = THIS_MODULE;
	exp_info.ops = &ion_dma_buf_ops;
	exp_info.size = len;
	exp_info.flags = O_RDWR | O_CLOEXEC;
	exp_info.priv = buf;

	dmabuf = dma_buf_export(&exp_info);
	if (IS_ERR(dmabuf)) {
		for (i = 0; i < n_pages; i++)
			__free_pages(buf->pages[i], 0);
		kvfree(buf->pages);
		mutex_destroy(&buf->lock);
		kfree(buf);
		return dmabuf;
	}
	return dmabuf;
}

/*
 * Acquire an independent dma_buf reference owned by the handle, initialize
 * h->dmabuf before publishing h via idr_alloc(), and initialize h->id before
 * releasing client->lock. Return the integer id so callers never dereference
 * h outside client->lock.
 */
static int ion_handle_create(struct ion_client *client, struct dma_buf *dmabuf)
{
	struct ion_handle *h;
	int id;

	h = kzalloc(sizeof(*h), GFP_KERNEL);
	if (!h)
		return -ENOMEM;

	get_dma_buf(dmabuf);
	h->dmabuf = dmabuf;

	mutex_lock(&client->lock);
	id = idr_alloc(&client->handles, h, 1, 0, GFP_KERNEL);
	if (id >= 0)
		h->id = id;
	mutex_unlock(&client->lock);

	if (id < 0) {
		dma_buf_put(dmabuf);
		kfree(h);
		return id;
	}
	return id;
}

/*
 * Return a referenced dma_buf, not the handle itself. Another thread can
 * remove and free the handle through ION_IOC_FREE after the lock is dropped.
 */
static struct dma_buf *ion_handle_get(struct ion_client *client, int id)
{
	struct ion_handle *h;
	struct dma_buf *dmabuf = NULL;

	if (id <= 0)
		return NULL;

	mutex_lock(&client->lock);
	h = idr_find(&client->handles, id);
	if (h) {
		dmabuf = h->dmabuf;
		get_dma_buf(dmabuf);
	}
	mutex_unlock(&client->lock);
	return dmabuf;
}

static int ion_handle_destroy_by_id(struct ion_client *client, int id)
{
	struct ion_handle *h;

	if (id <= 0)
		return -EINVAL;

	mutex_lock(&client->lock);
	h = idr_remove(&client->handles, id);
	mutex_unlock(&client->lock);

	if (!h)
		return -EINVAL;

	dma_buf_put(h->dmabuf);
	kfree(h);
	return 0;
}

/* ---- ioctl ---- */
static long ion_ioctl_alloc(unsigned long arg)
{
	struct ion_allocation_data data;
	struct dma_buf *dmabuf;
	size_t len;
	unsigned int mask;
	int fd;

	if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
		return -EFAULT;

	if (data.len == 0 || data.len > ION_MAX_ALLOC_SIZE)
		return -EINVAL;
	len = PAGE_ALIGN((size_t)data.len);

	/*
	 * ION v4 ABI: heap_id_mask is at +8. The old ABI had align at +8 and
	 * the heap mask at +12, so fall back to flags when the mask has no
	 * known heap bits set.
	 */
	mask = data.heap_id_mask;
	if ((mask & ((1U << ION_HEAP_COUNT) - 1)) == 0)
		mask = data.flags;

	dmabuf = ion_alloc_buffer(len, mask);
	if (IS_ERR(dmabuf))
		return PTR_ERR(dmabuf);

	if (!dmabuf->file) {
		dma_buf_put(dmabuf);
		return -EINVAL;
	}

	fd = get_unused_fd_flags(O_CLOEXEC);
	if (fd < 0) {
		dma_buf_put(dmabuf);
		return fd;
	}

	data.fd = (__u32)fd;
	data.unused = 0;
	if (copy_to_user((void __user *)arg, &data, sizeof(data))) {
		put_unused_fd(fd);
		dma_buf_put(dmabuf);
		return -EFAULT;
	}

	/* fd_install transfers ownership of dmabuf's file ref to the fd table. */
	fd_install(fd, dmabuf->file);
	return 0;
}

static long ion_ioctl_free(struct ion_client *client, unsigned long arg)
{
	struct ion_handle_data data;

	if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
		return -EFAULT;

	return ion_handle_destroy_by_id(client, data.handle);
}

static long ion_ioctl_map(struct ion_client *client, unsigned long arg)
{
	struct ion_fd_data data;
	struct dma_buf *dmabuf;
	int fd;

	if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
		return -EFAULT;

	dmabuf = ion_handle_get(client, data.handle);
	if (!dmabuf)
		return -EINVAL;

	if (!dmabuf->file) {
		dma_buf_put(dmabuf);
		return -EINVAL;
	}

	fd = get_unused_fd_flags(O_CLOEXEC);
	if (fd < 0) {
		dma_buf_put(dmabuf);
		return fd;
	}

	data.fd = fd;
	if (copy_to_user((void __user *)arg, &data, sizeof(data))) {
		put_unused_fd(fd);
		dma_buf_put(dmabuf);
		return -EFAULT;
	}

	fd_install(fd, dmabuf->file);
	return 0;
}

static long ion_ioctl_import(struct ion_client *client, unsigned long arg)
{
	struct ion_fd_data data;
	struct dma_buf *dmabuf;
	int id;

	if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
		return -EFAULT;

	dmabuf = dma_buf_get(data.fd);
	if (IS_ERR(dmabuf))
		return PTR_ERR(dmabuf);

	id = ion_handle_create(client, dmabuf);
	/* Always drop the temporary ref from dma_buf_get(); handle holds its own. */
	dma_buf_put(dmabuf);
	if (id < 0)
		return id;

	data.handle = id;
	if (copy_to_user((void __user *)arg, &data, sizeof(data))) {
		ion_handle_destroy_by_id(client, id);
		return -EFAULT;
	}
	return 0;
}

static long ion_ioctl_sync(unsigned long arg)
{
	struct ion_fd_data data;
	struct dma_buf *dmabuf;
	int ret;

	if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
		return -EFAULT;

	dmabuf = dma_buf_get(data.fd);
	if (IS_ERR(dmabuf))
		return PTR_ERR(dmabuf);

	ret = dma_buf_begin_cpu_access(dmabuf, DMA_BIDIRECTIONAL);
	if (!ret)
		ret = dma_buf_end_cpu_access(dmabuf, DMA_BIDIRECTIONAL);
	dma_buf_put(dmabuf);
	return ret;
}

static long ion_heap_query(unsigned long arg)
{
	struct ion_heap_query q;
	struct ion_heap_data *heaps = NULL;
	unsigned int i, n;

	if (copy_from_user(&q, (void __user *)arg, sizeof(q)))
		return -EFAULT;

	n = min_t(unsigned int, q.cnt, ION_HEAP_COUNT);
	if (n && q.heaps) {
		heaps = kcalloc(n, sizeof(*heaps), GFP_KERNEL);
		if (!heaps)
			return -ENOMEM;
		for (i = 0; i < n; i++) {
			strscpy(heaps[i].name, ion_heaps[i].name,
				sizeof(heaps[i].name));
			heaps[i].type = ion_heaps[i].type;
			heaps[i].heap_id = i;
		}
		if (copy_to_user(u64_to_user_ptr(q.heaps), heaps,
				 n * sizeof(*heaps))) {
			kfree(heaps);
			return -EFAULT;
		}
		kfree(heaps);
	}
	q.cnt = ION_HEAP_COUNT;
	if (copy_to_user((void __user *)arg, &q, sizeof(q)))
		return -EFAULT;
	return 0;
}

static long ion_ioctl(struct file *file, unsigned int cmd, unsigned long arg)
{
	struct ion_client *client = file->private_data;
	struct ion_custom_data cdata;

	if (!client)
		return -EINVAL;

	switch (cmd) {
	case ION_IOC_ALLOC:
		return ion_ioctl_alloc(arg);
	case ION_IOC_FREE:
		return ion_ioctl_free(client, arg);
	case ION_IOC_MAP:
	case ION_IOC_SHARE:
		return ion_ioctl_map(client, arg);
	case ION_IOC_IMPORT:
		return ion_ioctl_import(client, arg);
	case ION_IOC_SYNC:
		return ion_ioctl_sync(arg);
	case ION_IOC_HEAP_QUERY:
		return ion_heap_query(arg);
	case ION_IOC_CUSTOM:
		if (copy_from_user(&cdata, (void __user *)arg, sizeof(cdata)))
			return -EFAULT;
		if (cdata.cmd == ION_IOC_HEAP_QUERY)
			return ion_heap_query(cdata.arg);
		return -EINVAL;
	default:
		pr_debug("ion_compat: unknown ioctl 0x%x\n", cmd);
		return -ENOTTY;
	}
}

#ifdef CONFIG_COMPAT
static long ion_compat_ioctl(struct file *file, unsigned int cmd,
			     unsigned long arg)
{
	struct compat_ion_custom_data data32;

	switch (cmd) {
	case COMPAT_ION_IOC_CUSTOM:
		if (copy_from_user(&data32, compat_ptr(arg), sizeof(data32)))
			return -EFAULT;
		if (data32.cmd == ION_IOC_HEAP_QUERY)
			return ion_heap_query((unsigned long)compat_ptr(data32.arg));
		return -EINVAL;
	case ION_IOC_CUSTOM:
		return -ENOTTY;
	case ION_IOC_ALLOC:
	case ION_IOC_FREE:
	case ION_IOC_MAP:
	case ION_IOC_SHARE:
	case ION_IOC_IMPORT:
	case ION_IOC_SYNC:
	case ION_IOC_HEAP_QUERY:
		return ion_ioctl(file, cmd, (unsigned long)compat_ptr(arg));
	default:
		pr_debug("ion_compat: unknown compat ioctl 0x%x\n", cmd);
		return -ENOTTY;
	}
}
#endif

static const struct file_operations ion_fops = {
	.owner		= THIS_MODULE,
	.open		= ion_open,
	.release	= ion_file_release,
	.unlocked_ioctl	= ion_ioctl,
#ifdef CONFIG_COMPAT
	.compat_ioctl	= ion_compat_ioctl,
#endif
};

static struct miscdevice ion_misc = {
	.minor	= MISC_DYNAMIC_MINOR,
	.name	= "ion",
	.fops	= &ion_fops,
	.mode	= 0666,
};

static int __init ion_compat_init(void)
{
	int ret = misc_register(&ion_misc);

	if (ret) {
		pr_err("ion_compat: misc_register failed %d\n", ret);
		return ret;
	}
	pr_info("ion_compat: /dev/ion ready, heaps=%zu\n", ION_HEAP_COUNT);
	return 0;
}

static void __exit ion_compat_exit(void)
{
	misc_deregister(&ion_misc);
	pr_info("ion_compat: unloaded\n");
}

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 13, 0)
MODULE_IMPORT_NS("DMA_BUF");
#elif LINUX_VERSION_CODE >= KERNEL_VERSION(5, 16, 0)
MODULE_IMPORT_NS(DMA_BUF);
#endif

module_init(ion_compat_init);
module_exit(ion_compat_exit);
MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("Minimal ION compatibility shim over dma-buf for kernels without CONFIG_ION");
