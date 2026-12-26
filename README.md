**English** | [简体中文](README.zh-CN.md)

# PaeoniaOS-Devices / hisilicon-charlotte-kernel

**OpenHarmony / HarmonyOS Pure-Source Kernel Patch Stack, DeviceTree/ACPI Overlays & Out-of-Tree Modules for HiSilicon Charlotte (`Kirin 9000S / 9000C / T90`)**

> **Early Development & Compliance**: **Bringing HarmonyOS to more devices.** PaeoniaOS (an open-source project porting HarmonyOS & OpenHarmony to non-native hardware, not a standalone operating system) is under active development and interfaces may change. Public repositories contain source code, recipes, and documentation only (no proprietary firmware or prebuilt commercial images); see [`LEGAL.md`](https://github.com/PaeoniaOS/.github/blob/main/LEGAL.md) for full compliance and non-affiliation terms.

> **Repository Status**: Stage 1 runs the stock UOS `5.10.97-arm64-desktop-full` vendor kernel unmodified, so the patch series is intentionally empty. The repository currently documents the upstream and vendor baselines, records the required config fragment, and provides an optional ION compatibility module. No native OpenHarmony desktop is claimed yet.

---

## Scope & License Separation

This repository is strictly licensed under **`GPL-2.0-only`** and separated from userspace `Apache-2.0` components in [`PaeoniaOS-Devices/hisilicon-charlotte-bsp`](https://github.com/PaeoniaOS-Devices/hisilicon-charlotte-bsp).

Store only OpenHarmony / HarmonyOS kernel patches, pure-text DeviceTree or ACPI sources/overlays (`.dts`/`.dtsi`/`.asl`), defconfig fragments, and open-source out-of-tree kernel module C sources here, referencing upstream Linux kernel trees by repository URL and commit/tag.

| Directory | Purpose |
| :--- | :--- |
| [`patches/`](patches/) | Ordered kernel patch series (`*.patch`) and config fragments for `Kirin 9000C` bring-up. |
| [`dts/huawei/qingyun-l420x/`](dts/huawei/qingyun-l420x/) | Pure-text DeviceTree and/or ACPI override sources for **Huawei Qingyun L420x**. |
| [`modules/`](modules/) | Open-source `GPL-2.0-only` out-of-tree kernel module sources and Kbuild recipes. |

---

## Related Repositories

- **Userspace BSP (`Apache-2.0`)**: [`PaeoniaOS-Devices/hisilicon-charlotte-bsp`](https://github.com/PaeoniaOS-Devices/hisilicon-charlotte-bsp)
- **Kernel ABI/KMI Verification SDK**: [`PaeoniaOS/gki-sdk`](https://github.com/PaeoniaOS/gki-sdk)
- **Porting Guidelines**: [`DEVICE-GUIDELINES.md`](https://github.com/PaeoniaOS/.github/blob/main/DEVICE-GUIDELINES.md)

## License & Compliance

- Licensed under the [GNU General Public License v2.0 only](LICENSE) (`GPL-2.0-only`). Never commit prebuilt kernel images (`Image`), compiled modules (`.ko`), or compiled DeviceTree/ACPI binaries (`.dtb`/`.dtbo`/`.aml`).
- **Compliance & Contributing**: Source and configuration only (zero proprietary binaries); commits require DCO 1.1 sign-off (`git commit -s`). See [`LEGAL.md`](https://github.com/PaeoniaOS/.github/blob/main/LEGAL.md) and [`CONTRIBUTING.md`](https://github.com/PaeoniaOS/.github/blob/main/CONTRIBUTING.md).
- **Non-Affiliation**: PaeoniaOS is an independent open-source porting project, not a standalone operating system or distribution, and is not affiliated with any silicon or device vendor; brand names are used solely for hardware compatibility identification.
