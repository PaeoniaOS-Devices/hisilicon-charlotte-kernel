**English** | [简体中文](README.zh-CN.md)

# Out-of-Tree Kernel Modules (`modules/`)

Store open-source `GPL-2.0-only` out-of-tree kernel module C sources and
`Kbuild` / `Makefile` recipes for `Kirin 9000C` here. Prebuilt `.ko` binaries
are strictly forbidden.

## Modules

| Directory | Purpose | Status |
| :--- | :--- | :--- |
| [`ion/`](ion/) | Optional ION v4 compatibility device over `dma_buf` for vendor kernels without `CONFIG_ION` or `CONFIG_DMABUF_HEAPS`. | Experimental, not required by the current DRM path. |
