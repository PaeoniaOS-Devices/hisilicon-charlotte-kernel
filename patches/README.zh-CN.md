[English](README.md) | **简体中文**

# 内核补丁与配置片段（`patches/`）

本目录用于存放面向 `Kirin 9000C` Linux 基线的按序编号 `GPL-2.0-only` 内核
补丁（`0001-*.patch`）与内核配置片段（`*.fragment`）。

- [`SERIES.zh-CN.md`](SERIES.zh-CN.md) 记录上游内核仓库、标签与提交、vendor 基线以及
  当前补丁顺序。
- [`defconfig/kirin9000c-l420x-required.fragment`](defconfig/kirin9000c-l420x-required.fragment)
  记录 OpenHarmony 用户态所需的基础配置项。

当前 Stage 1 序列有意为空：本移植直接运行未修改的 UOS
`5.10.97-arm64-desktop-full` 原厂内核。不要添加合成或未使用的补丁。
