**English** | [简体中文](README.zh-CN.md)

# ION Compatibility Module (`modules/ion/`)

Optional out-of-tree module that exposes an ION v4 ioctl device at `/dev/ion`
on vendor kernels that provide `CONFIG_DMA_SHARED_BUFFER` but neither
`CONFIG_ION` nor `CONFIG_DMABUF_HEAPS`.

The current L420x UOS `5.10.97-arm64-desktop-full` kernel is such a baseline.
The module implements `ALLOC`, `FREE`, `MAP`, `SHARE`, `IMPORT`, `SYNC` and
`CUSTOM(HEAP_QUERY)` on top of the exported `dma_buf_*` API. Handles are
isolated per open file descriptor, each `dma_buf_attachment` owns its own
`sg_table`, `ION_IOC_SYNC` delegates to `dma_buf_{begin,end}_cpu_access()`,
and `compat_ioctl` translates 32-bit `ION_IOC_CUSTOM` payloads. The `system`, `system-uncached` and `ion-dma` heaps are backed by individually
allocated order-0 pages (so `ion-dma` does **not** guarantee physically
contiguous memory). For `system-uncached`, `ion_alloc_buffer()` flushes the
`__GFP_ZERO` cache lines to PoC through a temporary `sg_table` with
`dma_map_sgtable()` / `dma_unmap_sgtable()` (`DMA_BIDIRECTIONAL`) on
`ion_misc.this_device` before exposing the buffer, and `ion_mmap()` requires
`VM_SHARED` while writing `pgprot_writecombine()` directly into
`vma->vm_page_prot` so `mprotect()` cannot revert mappings to cacheable.
Attached non-coherent devices synchronize through the DMA mapping API using
each attachment's mapped direction without relying on unexported
architecture-private cache helpers.

Heap selection requires a matching bit in `heap_id_mask` and returns `-ENODEV`
otherwise (no fallback to `flags` or a default heap). Allocations use
`__GFP_ACCOUNT` for memcg accounting, check `fatal_signal_pending()` and call
`cond_resched()` every 64 pages, and enforce a 1 GiB global active allocation
cap (`ION_MAX_TOTAL_ALLOC_BYTES`), a 256 MiB single-buffer cap, and a 1024
handle-per-client cap (`ION_MAX_HANDLES_PER_CLIENT`).

Version guards (`LINUX_VERSION_CODE`) keep compatibility across the target
UOS `5.10.97` kernel and Linux 6.x headers (`MODULE_IMPORT_NS("DMA_BUF")` on
Linux 6.13+, `MODULE_IMPORT_NS(DMA_BUF)` on earlier kernels including
vendor-backported `5.10.97`).

## Status

- **Optional / experimental.** It is not required by the current DRM
  dumb-buffer and PRIME display path.
- The source is provided for bring-up and review. Build it against the exact
  target kernel headers before loading it.
- `ion_compat` is not a replacement for the upstream ION subsystem and does not
  claim ION semantics beyond the ioctls listed above.

## Build

```bash
make KDIR=/path/to/linux-5.10.97-build
```

The build produces `ion_compat.ko` in this directory. Kernel modules are build
artifacts and must never be committed.

## Load

```bash
insmod ion_compat.ko
ls -l /dev/ion
```

The device is created with mode `0660` by default. If non-root userspace
access is required, grant access to a dedicated group via udev rules or
product device policy rather than using world-writable permissions.

## License

`GPL-2.0-only`. See the repository `LICENSE`.
