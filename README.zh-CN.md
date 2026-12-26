[English](README.md) | **简体中文**

# PaeoniaOS-Devices / hisilicon-charlotte-kernel

**海思 Charlotte（`Kirin 9000S / 9000C / T90`）芯片家族 OpenHarmony / HarmonyOS 纯源码内核补丁栈、设备树/ACPI 与树外模块仓**

> **开发阶段与合规说明**：**把鸿蒙带到更多设备。** PaeoniaOS（并非独立操作系统或发行版，而是面向非原生硬件的 HarmonyOS 与 OpenHarmony 移植项目）处于早期迭代阶段，接口与目录结构仍可能调整。公开仓库仅存放开源代码、构建配方与文档，不托管任何闭源固件或商业预编译镜像；完整合规与非官方关联说明见 [`LEGAL.zh-CN.md`](https://github.com/PaeoniaOS/.github/blob/main/LEGAL.zh-CN.md)。

> **仓库状态**：Stage 1 直接运行未修改的 UOS `5.10.97-arm64-desktop-full` 原厂内核，因此补丁序列有意为空。仓库当前记录上游与 vendor 基线、所需配置片段，并提供可选的 ION 兼容模块；尚不宣称原生 OpenHarmony 桌面可用。

---

## 仓库职责与协议隔离

本仓库严格采用 **`GPL-2.0-only`** 开源协议，与用户态 `Apache-2.0` 仓库 [`PaeoniaOS-Devices/hisilicon-charlotte-bsp`](https://github.com/PaeoniaOS-Devices/hisilicon-charlotte-bsp) 分仓隔离。

本仓仅存放面向 OpenHarmony / HarmonyOS 适配的内核补丁（`.patch`）、纯文本设备树或 ACPI 源码覆盖层（`.dts`/`.dtsi`/`.asl`）、配置片段以及开源树外内核模块 C 源码，并在文档中注明上游内核仓库地址与基线提交。

| 目录 | 职责说明 |
| :--- | :--- |
| [`patches/`](patches/README.zh-CN.md) | 按序编号的 `Kirin 9000C` 适配内核补丁集与内核配置片段。 |
| [`dts/huawei/qingyun-l420x/`](dts/huawei/qingyun-l420x/README.zh-CN.md) | **华为擎云 L420x** 的纯文本设备树与 ACPI 覆盖层源码。 |
| [`modules/`](modules/README.zh-CN.md) | 开源 `GPL-2.0-only` 树外内核模块源码与构建规则。 |

---

## 关联仓库

- **配套用户态 BSP 仓（`Apache-2.0`）**：[`PaeoniaOS-Devices/hisilicon-charlotte-bsp`](https://github.com/PaeoniaOS-Devices/hisilicon-charlotte-bsp)
- **内核 ABI/KMI 检查工具箱**：[`PaeoniaOS/gki-sdk`](https://github.com/PaeoniaOS/gki-sdk)
- **移植指南**：[`DEVICE-GUIDELINES.zh-CN.md`](https://github.com/PaeoniaOS/.github/blob/main/DEVICE-GUIDELINES.zh-CN.md)

## 开源许可与合规

- 采用 [GNU General Public License v2.0 only](LICENSE)（`GPL-2.0-only`）开源发布；严禁提交预编译内核镜像（`Image`）、编译产物（`.ko`）或设备树/ACPI 二进制（`.dtb`/`.dtbo`/`.aml`）。
- **开源合规与贡献**：仅接收纯文本源码与配置（不含任何闭源固件或编译二进制），提交须附带 DCO 1.1 签名（`git commit -s`），详见 [`LEGAL.zh-CN.md`](https://github.com/PaeoniaOS/.github/blob/main/LEGAL.zh-CN.md) 与 [`CONTRIBUTING.zh-CN.md`](https://github.com/PaeoniaOS/.github/blob/main/CONTRIBUTING.zh-CN.md)。
- **非官方声明**：PaeoniaOS 为独立开源移植项目，并非独立操作系统或发行版，与各芯片及终端厂商无隶属或背书关系，文中品牌名称仅用于硬件兼容说明。
