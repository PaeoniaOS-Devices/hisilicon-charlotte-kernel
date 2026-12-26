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
#include <linux/atomic.h>
#include <linux/sched.h>
#include <linux/sched/signal.h>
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

#define ION_MAX_ALLOC_SIZE		(256ULL << 20)
#define ION_MAX_TOTAL_ALLOC_BYTES	(1ULL << 30)	/* 1 GiB global cap */
#define ION_MAX_HANDLES_PER_CLIENT	1024U

static atomic64_t g_total_alloc_bytes = ATOMIC64_INIT(0);
static struct miscdevice ion_misc;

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
	unsigned int handle_count;
	struct mutex lock;	/* protects handles idr, handle_count, and publication */
};

struct ion_handle {
	int id;
	struct dma_buf *dmabuf;
};

static int ion_reserve_bytes(size_t len)
{
	s64 cur, next;

	if (len == 0 || len > ION_MAX_TOTAL_ALLOC_BYTES)
		return -ENOMEM;

	cur = atomic64_read(&g_total_alloc_bytes);
	for (;;) {
		if ((u64)cur > ION_MAX_TOTAL_ALLOC_BYTES - len)
			return -ENOMEM;
		next = cur + (s64)len;
		if (atomic64_try_cmpxchg(&g_total_alloc_bytes, &cur, next))
			return 0;
	}
}

static void ion_unreserve_bytes(size_t len)
{
	s64 prev;

	prev = atomic64_sub_return((s64)len, &g_total_alloc_bytes);
	WARN_ON_ONCE(prev < 0);
}

static int ion_open(struct inode *inode, struct file *file)
{
	struct ion_client *client;

	client = kzalloc(sizeof(*client), GFP_KERNEL | __GFP_ACCOUNT);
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
		if (client->handle_count > 0)
			client->handle_count--;
		dma_buf_put(h->dmabuf);
		kfree(h);
	}
	WARN_ON_ONCE(client->handle_count != 0);
	idr_destroy(&client->handles);
	mutex_destroy(&client->lock);
	kfree(client);
	file->private_data = NULL;
	return 0;
}

/*
 * Write-combine mapping note for ARM64:
 * Pages are allocated via alloc_pages(__GFP_ZERO) through the cacheable linear
 * map. For uncached heaps, ion_alloc_buffer() cleans the zeroed cache lines to
 * PoC via dma_map_sgtable()/dma_unmap_sgtable() on ion_misc.this_device before
 * exposing the buffer. ion_mmap() requires VM_SHARED and writes the WC
 * protection directly into vma->vm_page_prot so mprotect() cannot silently
 * revert it to cacheable. Attached non-coherent devices synchronize via
 * dma_sync_sgtable_for_{cpu,device}() using each attachment's mapped direction.
 */
static int ion_mmap(struct dma_buf *dmabuf, struct vm_area_struct *vma)
{
	struct ion_buffer *buf = dmabuf->priv;
	unsigned long size = vma->vm_end - vma->vm_start;
	unsigned long off = vma->vm_pgoff;
	unsigned long n, i;
	int ret;

	if (!(vma->vm_flags & VM_SHARED))
		return -EINVAL;
	if (!size || (size & ~PAGE_MASK))
		return -EINVAL;
	if (off >= buf->n_pages)
		return -EINVAL;

	n = size >> PAGE_SHIFT;
	if (n > buf->n_pages - off)
		return -EINVAL;

	if (buf->uncached)
		vma->vm_page_prot = pgprot_writecombine(vma->vm_page_prot);

	for (i = 0; i < n; i++) {
		ret = remap_pfn_range(vma, vma->vm_start + (i << PAGE_SHIFT),
				      page_to_pfn(buf->pages[off + i]),
				      PAGE_SIZE, vma->vm_page_prot);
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

	a = kzalloc(sizeof(*a), GFP_KERNEL | __GFP_ACCOUNT);
	if (!a)
		return -ENOMEM;

	a->sgt = kzalloc(sizeof(*a->sgt), GFP_KERNEL | __GFP_ACCOUNT);
	if (!a->sgt) {
		kfree(a);
		return -ENOMEM;
	}

	ret = sg_alloc_table_from_pages(a->sgt, buf->pages, buf->n_pages,
					0, buf->len,
					GFP_KERNEL | __GFP_ACCOUNT);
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
	if (was_mapped) {
		WARN_ON_ONCE(1);
		dma_unmap_sgtable(a->dev, a->sgt, dir, 0);
	}
	mutex_unlock(&buf->lock);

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
	 * Hold buf->lock across dma_map_sgtable() so concurrent map, unmap,
	 * detach, or CPU sync calls cannot race on a->sgt or leak an IOVA.
	 * dma_map_sgtable() passes orig_nents, stores the merged count in
	 * sgt->nents, and performs CPU cache synchronization (attrs = 0).
	 */
	mutex_lock(&buf->lock);
	if (a->mapped) {
		mutex_unlock(&buf->lock);
		return ERR_PTR(-EBUSY);
	}
	ret = dma_map_sgtable(attach->dev, a->sgt, dir, 0);
	if (ret) {
		mutex_unlock(&buf->lock);
		return ERR_PTR(ret);
	}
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

	if (!a || !sgt || a->sgt != sgt)
		return;

	mutex_lock(&buf->lock);
	if (!a->mapped) {
		mutex_unlock(&buf->lock);
		return;
	}
	/* dma_unmap_sgtable() always uses sgt->orig_nents. */
	WARN_ON_ONCE(dir != a->dir);
	dma_unmap_sgtable(attach->dev, sgt, a->dir, 0);
	a->mapped = false;
	a->dir = DMA_NONE;
	mutex_unlock(&buf->lock);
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
	ion_unreserve_bytes(buf->len);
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
			dma_sync_sgtable_for_cpu(a->dev, a->sgt, a->dir);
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
			dma_sync_sgtable_for_device(a->dev, a->sgt, a->dir);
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
	gfp_t gfp = GFP_KERNEL | __GFP_ZERO | __GFP_NOWARN | __GFP_ACCOUNT;
	unsigned int n_pages = (unsigned int)(len >> PAGE_SHIFT);
	unsigned int i;
	bool uncached = false;
	bool found = false;
	int err;

	if (!n_pages)
		return ERR_PTR(-EINVAL);

	for (i = 0; i < ION_HEAP_COUNT; i++) {
		if (heap_mask & BIT(i)) {
			uncached = ion_heaps[i].uncached;
			found = true;
			break;
		}
	}
	if (!found)
		return ERR_PTR(-ENODEV);

	err = ion_reserve_bytes(len);
	if (err)
		return ERR_PTR(err);

	buf = kzalloc(sizeof(*buf), GFP_KERNEL | __GFP_ACCOUNT);
	if (!buf) {
		ion_unreserve_bytes(len);
		return ERR_PTR(-ENOMEM);
	}

	buf->len = len;
	buf->uncached = uncached;
	buf->n_pages = n_pages;
	mutex_init(&buf->lock);
	INIT_LIST_HEAD(&buf->attachments);

	buf->pages = kvmalloc_array(n_pages, sizeof(struct page *),
				    GFP_KERNEL | __GFP_ACCOUNT);
	if (!buf->pages) {
		err = -ENOMEM;
		goto err_free_buf;
	}

	for (i = 0; i < n_pages; i++) {
		if (i && (i & 63) == 0) {
			if (fatal_signal_pending(current)) {
				err = -EINTR;
				goto err_free_pages;
			}
			cond_resched();
		}
		buf->pages[i] = alloc_pages(gfp, 0);
		if (!buf->pages[i]) {
			err = -ENOMEM;
			goto err_free_pages;
		}
	}

	if (uncached) {
		struct sg_table sgt = { };

		/*
		 * Clean __GFP_ZERO dirty cache lines to PoC before exposing
		 * uncached mappings to userspace so stale DRAM data cannot leak
		 * and delayed writebacks cannot overwrite WC writes.
		 */
		if (!ion_misc.this_device) {
			err = -ENODEV;
			goto err_free_pages;
		}
		err = sg_alloc_table_from_pages(&sgt, buf->pages, buf->n_pages,
						0, buf->len,
						GFP_KERNEL | __GFP_ACCOUNT);
		if (err)
			goto err_free_pages;

		err = dma_map_sgtable(ion_misc.this_device, &sgt,
				      DMA_BIDIRECTIONAL, 0);
		if (err) {
			sg_free_table(&sgt);
			goto err_free_pages;
		}

		dma_unmap_sgtable(ion_misc.this_device, &sgt,
				  DMA_BIDIRECTIONAL, 0);
		sg_free_table(&sgt);
	}

	exp_info.exp_name = "ion-compat";
	exp_info.owner = THIS_MODULE;
	exp_info.ops = &ion_dma_buf_ops;
	exp_info.size = len;
	exp_info.flags = O_RDWR | O_CLOEXEC;
	exp_info.priv = buf;

	dmabuf = dma_buf_export(&exp_info);
	if (IS_ERR(dmabuf)) {
		err = PTR_ERR(dmabuf);
		goto err_free_pages;
	}
	return dmabuf;

err_free_pages:
	while (i--)
		__free_pages(buf->pages[i], 0);
	kvfree(buf->pages);
err_free_buf:
	mutex_destroy(&buf->lock);
	kfree(buf);
	ion_unreserve_bytes(len);
	return ERR_PTR(err);
}

/*
 * Acquire an independent dma_buf reference owned by the handle, initialize
 * h->dmabuf before publishing h via idr_alloc(), and initialize h->id before
 * releasing client->lock. Return the integer id and optionally store h solely
 * as an opaque identity token for rollback checks under client->lock.
 */
static int ion_handle_create(struct ion_client *client, struct dma_buf *dmabuf,
			     struct ion_handle **out_h)
{
	struct ion_handle *h;
	int id;

	if (out_h)
		*out_h = NULL;

	h = kzalloc(sizeof(*h), GFP_KERNEL | __GFP_ACCOUNT);
	if (!h)
		return -ENOMEM;

	get_dma_buf(dmabuf);
	h->dmabuf = dmabuf;

	mutex_lock(&client->lock);
	if (client->handle_count >= ION_MAX_HANDLES_PER_CLIENT) {
		mutex_unlock(&client->lock);
		dma_buf_put(dmabuf);
		kfree(h);
		return -ENOMEM;
	}
	id = idr_alloc(&client->handles, h, 1, 0, GFP_KERNEL | __GFP_ACCOUNT);
	if (id >= 0) {
		h->id = id;
		client->handle_count++;
	}
	mutex_unlock(&client->lock);

	if (id < 0) {
		dma_buf_put(dmabuf);
		kfree(h);
		return id;
	}
	if (out_h)
		*out_h = h;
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
	if (h && client->handle_count > 0)
		client->handle_count--;
	mutex_unlock(&client->lock);

	if (!h)
		return -EINVAL;

	dma_buf_put(h->dmabuf);
	kfree(h);
	return 0;
}

static int ion_handle_destroy_expected(struct ion_client *client, int id,
				       const struct ion_handle *expected_h)
{
	struct ion_handle *h = NULL;

	if (id <= 0 || !expected_h)
		return -EINVAL;

	mutex_lock(&client->lock);
	if (idr_find(&client->handles, id) == expected_h) {
		h = idr_remove(&client->handles, id);
		if (h && client->handle_count > 0)
			client->handle_count--;
	}
	mutex_unlock(&client->lock);

	if (!h)
		return -ENOENT;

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
	int fd;

	if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
		return -EFAULT;

	if (data.len == 0 || data.len > ION_MAX_ALLOC_SIZE)
		return -EINVAL;
	len = PAGE_ALIGN((size_t)data.len);

	dmabuf = ion_alloc_buffer(len, data.heap_id_mask);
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
	struct ion_handle *h = NULL;
	int id;

	if (copy_from_user(&data, (void __user *)arg, sizeof(data)))
		return -EFAULT;

	dmabuf = dma_buf_get(data.fd);
	if (IS_ERR(dmabuf))
		return PTR_ERR(dmabuf);

	id = ion_handle_create(client, dmabuf, &h);
	/* Always drop the temporary ref from dma_buf_get(); handle holds its own. */
	dma_buf_put(dmabuf);
	if (id < 0)
		return id;

	data.handle = id;
	if (copy_to_user((void __user *)arg, &data, sizeof(data))) {
		ion_handle_destroy_expected(client, id, h);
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

	if (!q.heaps) {
		q.cnt = ION_HEAP_COUNT;
	} else {
		n = min_t(unsigned int, q.cnt, ION_HEAP_COUNT);
		if (n) {
			heaps = kcalloc(n, sizeof(*heaps),
					GFP_KERNEL | __GFP_ACCOUNT);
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
		q.cnt = n;
	}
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
	.mode	= 0660,
};

static int __init ion_compat_init(void)
{
	int ret = misc_register(&ion_misc);

	if (ret) {
		pr_err("ion_compat: misc_register failed %d\n", ret);
		return ret;
	}
	if (!ion_misc.this_device) {
		pr_err("ion_compat: misc device unavailable\n");
		misc_deregister(&ion_misc);
		return -ENODEV;
	}
	ret = dma_coerce_mask_and_coherent(ion_misc.this_device,
					   DMA_BIT_MASK(64));
	if (ret) {
		pr_err("ion_compat: dma_coerce_mask_and_coherent failed %d\n",
		       ret);
		misc_deregister(&ion_misc);
		return ret;
	}
	pr_info("ion_compat: /dev/ion ready, heaps=%zu\n", ION_HEAP_COUNT);
	return 0;
}

static void __exit ion_compat_exit(void)
{
	misc_deregister(&ion_misc);
	WARN_ON_ONCE(atomic64_read(&g_total_alloc_bytes) != 0);
	pr_info("ion_compat: unloaded\n");
}

#if LINUX_VERSION_CODE >= KERNEL_VERSION(6, 13, 0)
MODULE_IMPORT_NS("DMA_BUF");
#else
MODULE_IMPORT_NS(DMA_BUF);
#endif

module_init(ion_compat_init);
module_exit(ion_compat_exit);
MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("Minimal ION compatibility shim over dma-buf for kernels without CONFIG_ION");
