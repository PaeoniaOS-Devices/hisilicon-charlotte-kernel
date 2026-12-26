[English](README.md) | **简体中文**

# ION 兼容模块（`modules/ion/`）

可选树外模块，在只有 `CONFIG_DMA_SHARED_BUFFER`、没有 `CONFIG_ION` 与
`CONFIG_DMABUF_HEAPS` 的 vendor 内核上提供 `/dev/ion` 的 ION v4 ioctl 设备。

L420x 当前的 UOS `5.10.97-arm64-desktop-full` 内核就是这样的基线。模块基于
已导出的 `dma_buf_*` API 实现 `ALLOC`、`FREE`、`MAP`、`SHARE`、`IMPORT`、
`SYNC` 与 `CUSTOM(HEAP_QUERY)`。句柄按打开的 `/dev/ion` 文件实例隔离，每个
`dma_buf_attachment` 持有独立 `sg_table`，`ION_IOC_SYNC` 委托给
`dma_buf_{begin,end}_cpu_access()`，并通过 `compat_ioctl` 转换 32 位
`ION_IOC_CUSTOM` 参数。`system`、`system-uncached` 与 `ion-dma` 三个堆当前均基于独立分配的 order-0
离散页实现（因此 `ion-dma` **不保证物理连续内存**）。对于 `system-uncached`，
`ion_alloc_buffer()` 在向用户态暴露缓冲前会基于临时 `sg_table` 在
`ion_misc.this_device` 上执行 `dma_map_sgtable()` / `dma_unmap_sgtable()`
（`DMA_BIDIRECTIONAL`），将 `__GFP_ZERO` 脏缓存行刷回 PoC；`ion_mmap()`
强制要求 `VM_SHARED` 并直接将 `pgprot_writecombine()` 写回
`vma->vm_page_prot`，避免 `mprotect()` 悄悄恢复为 cacheable 属性。已附加的
非一致性设备通过标准 DMA 映射 API 按各 attachment 的映射方向同步，不依赖
未导出的架构私有清缓存符号。

堆选择要求 `heap_id_mask` 命中已注册堆，否则直接返回 `-ENODEV`（不再回退至
`flags` 或默认堆）。内核分配统一附加 `__GFP_ACCOUNT` 纳入 memcg 计费，分配
循环每 64 页检查 `fatal_signal_pending()` 并调用 `cond_resched()`，同时实施
1 GiB 全局活跃分配字节上限（`ION_MAX_TOTAL_ALLOC_BYTES`）、256 MiB 单次分配
上限以及每客户端 1024 个句柄上限（`ION_MAX_HANDLES_PER_CLIENT`）。

源码通过 `LINUX_VERSION_CODE` 兼容宏兼顾目标 UOS `5.10.97` 与 Linux 6.x 头文件
（Linux 6.13+ 使用 `MODULE_IMPORT_NS("DMA_BUF")`，更早内核含厂商回移植
`DMA_BUF` 命名空间的 `5.10.97` 使用 `MODULE_IMPORT_NS(DMA_BUF)`）。

## 状态

- **可选 / 实验性**。当前 DRM dumb-buffer 与 PRIME 显示路径不依赖它。
- 源码用于 bring-up 与评审。加载前必须针对目标内核的精确头文件构建。
- `ion_compat` 不是上游 ION 子系统的替代品，也不声称支持上述 ioctl 之外的
  ION 语义。

## 构建

```bash
make KDIR=/path/to/linux-5.10.97-build
```

构建会在本目录生成 `ion_compat.ko`。内核模块属于构建产物，禁止提交。

## 加载

```bash
insmod ion_compat.ko
ls -l /dev/ion
```

设备节点默认权限为 `0660`。如需非 root 用户态访问，请通过 udev 规则或
产品设备策略按专属用户组授权，切勿默认配置为全局可写。

## 许可证

`GPL-2.0-only`。参见仓库 `LICENSE`。
