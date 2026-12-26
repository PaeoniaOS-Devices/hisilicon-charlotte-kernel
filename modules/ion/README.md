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
and `compat_ioctl` translates 32-bit `ION_IOC_CUSTOM` payloads. The `system`,
`system-uncached` and `dma` heaps are backed by individually allocated order-0
pages (`system-uncached` maps with `pgprot_writecombine()`; attached
non-coherent devices sync through the DMA mapping API without relying on
unexported architecture-private cache helpers).

Version guards (`LINUX_VERSION_CODE`) keep compatibility across the target
UOS `5.10.97` kernel and Linux 6.x headers (including `MODULE_IMPORT_NS`
syntax changes in Linux 5.16 and 6.13).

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

The device is created with mode `0666` for bring-up. Restrict it through the
device policy of the final product; do not ship the module with world-writable
access by default.

## License

`GPL-2.0-only`. See the repository `LICENSE`.
