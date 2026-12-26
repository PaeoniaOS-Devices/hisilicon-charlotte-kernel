[English](README.md) | **简体中文**

# ION 兼容模块（`modules/ion/`）

可选树外模块，在只有 `CONFIG_DMA_SHARED_BUFFER`、没有 `CONFIG_ION` 与
`CONFIG_DMABUF_HEAPS` 的 vendor 内核上提供 `/dev/ion` 的 ION v4 ioctl 设备。

L420x 当前的 UOS `5.10.97-arm64-desktop-full` 内核就是这样的基线。模块基于
已导出的 `dma_buf_*` API 实现 `ALLOC`、`FREE`、`MAP`、`SHARE`、`IMPORT`、
`SYNC` 与 `CUSTOM(HEAP_QUERY)`。句柄按打开的 `/dev/ion` 文件实例隔离，每个
`dma_buf_attachment` 持有独立 `sg_table`，`ION_IOC_SYNC` 委托给
`dma_buf_{begin,end}_cpu_access()`，并通过 `compat_ioctl` 转换 32 位
`ION_IOC_CUSTOM` 参数。`system`、`system-uncached` 与 `dma` 三个堆使用独立
order-0 页支撑（`system-uncached` 以 `pgprot_writecombine()` 映射，已附加的
非一致性设备通过标准 DMA 映射 API 同步，不依赖未导出的架构私有清缓存符号）。

源码通过 `LINUX_VERSION_CODE` 兼容宏兼顾目标 UOS `5.10.97` 与 Linux 6.x 头文件
（含 Linux 5.16 / 6.13 的 `MODULE_IMPORT_NS` 差异）。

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

bring-up 阶段设备权限为 `0666`。最终产品应通过设备策略收紧权限，不要默认
以全局可写方式发布该模块。

## 许可证

`GPL-2.0-only`。参见仓库 `LICENSE`。
