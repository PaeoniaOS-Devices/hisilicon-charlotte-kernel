**English** | [简体中文](README.zh-CN.md)

# Huawei Qingyun L420x Pure-Source DeviceTree & ACPI (`dts/huawei/qingyun-l420x/`)

Store pure UTF-8 `.dts` / `.dtsi` DeviceTree sources, overlay files, or `.asl`
ACPI override sources for **Huawei Qingyun L420x (`Kirin 9000C`)** here.
Compiled `.dtb` / `.dtbo` / `.aml` binaries are strictly forbidden in Git
history.

## Current status

No custom DeviceTree overlay is required for the Stage 1 boot path. The port
uses the stock UOS DTB and the stock vendor display nodes. This directory
therefore contains documentation only at the moment; it does not contain a
fabricated overlay.

When a real overlay is needed, add it as `l420x-<purpose>.dtsi` with a
`SPDX-License-Identifier: GPL-2.0-only` header and document the target base
DTB in this file.

## Stock DTB and ACPI provenance

The stock tables are device-local vendor data. Extract them for local analysis
only; do not commit the generated dumps.

```bash
# DeviceTree: /sys/firmware/fdt is a flattened DT blob.
dtc -I dtb -O dts -o l420x-stock.dts /sys/firmware/fdt

# ACPI: decompile the DSDT locally with iasl.
cp /sys/firmware/acpi/tables/DSDT ./DSDT
iasl -d DSDT
```

The UOS image reports the board as `ARMPC_FlemingX_VN1_1`, compatible
`hisilicon,charlotte`, model `HUAWEI Kirin 9000C`.

## Display and debug nodes observed in the stock DTB

- DRM/KMS node used by the userspace path: `/dev/dri/card0`.
- Backlight:
  `/sys/devices/platform/amba/fa04d000.i2c/i2c-4/4-002c/backlight/mipi2edp-backlight/`.
- EDP-over-I2C bridge node: `edp_i2c@77` with compatible
  `huawei,edp-over-i2c`.
- UART nodes: `uart@ff894000`, `uart@ff881000`, `uart@ff885000`,
  `uart@ffb82000` (aliases `serial0`, `serial4`, `serial5`, `serial6`).
- The stock DTB contains multiple `dkmd,panel_*` panel nodes. The active panel
  is selected by the vendor boot chain; do not hardcode a panel model in a
  generic overlay.

## Rules

- Pure text only: `.dts`, `.dtsi`, `.asl`.
- No `.dtb`, `.dtbo`, `.aml` or vendor firmware.
- No device serial numbers, MAC addresses, private keys or workstation paths.
- Keep the stock DTB/ACPI dumps out of Git; commit only our own overlay source.
