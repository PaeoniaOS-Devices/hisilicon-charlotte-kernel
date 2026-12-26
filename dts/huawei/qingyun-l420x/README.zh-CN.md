[English](README.md) | **简体中文**

# 华为擎云 L420x 纯源码设备树与 ACPI（`dts/huawei/qingyun-l420x/`）

本目录用于存放 **华为擎云 L420x（`Kirin 9000C`）** 的纯文本 `.dts` /
`.dtsi` 设备树源码、覆盖层或 `.asl` ACPI 源码，严禁提交编译后的 `.dtb` /
`.dtbo` / `.aml` 二进制文件。

## 当前状态

Stage 1 启动路径不需要自定义设备树覆盖层。移植直接使用 UOS 原厂 DTB 与
vendor 显示节点。因此本目录目前只有文档，没有为了填充目录而编造的覆盖层。

后续确实需要覆盖层时，请按 `l420x-<用途>.dtsi` 添加，文件头写明
`SPDX-License-Identifier: GPL-2.0-only`，并在本文件中记录目标基础 DTB。

## 原厂 DTB 与 ACPI 来源

原厂表属于设备本地 vendor 数据。只在本地提取分析，不要提交生成的 dump。

```bash
# 设备树：/sys/firmware/fdt 是扁平化 DT blob。
dtc -I dtb -O dts -o l420x-stock.dts /sys/firmware/fdt

# ACPI：用 iasl 在本地反编译 DSDT。
cp /sys/firmware/acpi/tables/DSDT ./DSDT
iasl -d DSDT
```

UOS 镜像报告的板级信息为 `ARMPC_FlemingX_VN1_1`，compatible 为
`hisilicon,charlotte`，model 为 `HUAWEI Kirin 9000C`。

## 原厂 DTB 中观察到的显示与调试节点

- 用户态路径使用的 DRM/KMS 节点：`/dev/dri/card0`。
- 背光：
  `/sys/devices/platform/amba/fa04d000.i2c/i2c-4/4-002c/backlight/mipi2edp-backlight/`。
- EDP-over-I2C 桥节点：`edp_i2c@77`，compatible 为
  `huawei,edp-over-i2c`。
- UART 节点：`uart@ff894000`、`uart@ff881000`、`uart@ff885000`、
  `uart@ffb82000`（别名 `serial0`、`serial4`、`serial5`、`serial6`）。
- 原厂 DTB 包含多个 `dkmd,panel_*` 面板节点。实际面板由 vendor 启动链选择；
  不要在通用覆盖层中硬编码某一款面板。

## 规则

- 只允许纯文本：`.dts`、`.dtsi`、`.asl`。
- 禁止 `.dtb`、`.dtbo`、`.aml` 或 vendor 固件。
- 不要包含设备序列号、MAC 地址、私钥或开发机路径。
- 原厂 DTB/ACPI dump 不进入 Git；只提交我们自己的覆盖层源码。
