[English](SERIES.md) | **简体中文**

# 内核补丁序列（`patches/`）

## 上游基线

- 仓库：<https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git>
- 标签：`v5.10.97`
- 提交：`c8ed22bd97d47b7803173c4e2bd3cfd52693cf7f`（annotated tag 对象：`64b9f9888a14554f55344ec25d1e02e5155f2c4c`）

## Vendor 基线

- 镜像：UOS `5.10.97-arm64-desktop-full`（海思 Kirin 9000C）
- 机型：华为擎云 L420x
- vendor 内核是华为/海思的下游树。检查到的镜像中没有发布精确源码提交；
  `uname -r` 报告为 `5.10.97-arm64-desktop-full`。
- 内核配置与 DTB 仅作为设备侧参考采集，本仓库不保存任何 vendor 二进制。

## 补丁序列

**本序列有意为空。** 当前 Stage 1 bring-up 直接运行未修改的原厂内核，
没有应用任何内核补丁，因此没有可导出的 `0001-*.patch`。

基线要求记录在
[`defconfig/kirin9000c-l420x-required.fragment`](defconfig/kirin9000c-l420x-required.fragment)。
该文件是需求快照，不是相对 vendor 配置的增量。

## 新增补丁

当确实需要内核改动时：

1. 按 `0001-<简短描述>.patch`、`0002-...` 的顺序添加；
2. 同步更新上面的上游与 vendor 基线；
3. 在本文件中为每个补丁写一行用途；
4. 发起 PR 前确认补丁能应用到记录的基线。

不要为了填充目录而添加合成或未使用的补丁。
