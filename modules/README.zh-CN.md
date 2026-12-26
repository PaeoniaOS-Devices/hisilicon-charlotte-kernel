[English](README.md) | **简体中文**

# 开源树外内核模块（`modules/`）

本目录用于存放 `Kirin 9000C` 平台的开源 `GPL-2.0-only` 树外内核模块 C 源码
与 `Kbuild` / `Makefile`，严禁提交预编译 `.ko` 二进制文件。

## 模块

| 目录 | 用途 | 状态 |
| :--- | :--- | :--- |
| [`ion/`](ion/README.zh-CN.md) | 面向没有 `CONFIG_ION` 与 `CONFIG_DMABUF_HEAPS` 的 vendor 内核，基于 `dma_buf` 提供可选的 ION v4 兼容设备。 | 实验性；当前 DRM 路径不依赖。 |
