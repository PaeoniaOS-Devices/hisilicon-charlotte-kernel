# AGENTS.md (PaeoniaOS-Devices/hisilicon-charlotte-kernel)

## 1. Identity & Real Status
- **Repository**: `PaeoniaOS-Devices/hisilicon-charlotte-kernel` - Kernel patch series, defconfig fragments, DeviceTree/ACPI docs, and optional out-of-tree ION module for HiSilicon Charlotte (`Kirin 9000S / 9000C`).
- **Real Status**: `Host-Tested-Only` (CI validates defconfig syntax and builds `modules/ion/ion_compat.ko` against runner host kernel headers; Stage 1 runs unmodified stock UOS `5.10.97-arm64-desktop-full`).
- **Scope**: Pure-source kernel artifacts for porting; **not** a standalone operating system, with **zero** compiled `Image`, `.ko`, `.dtb`/`.dtbo`/`.aml`, or vendor firmware committed.

## 2. Directory Ownership & Key Symbols
- `patches/`: `SERIES.md`, `SERIES.zh-CN.md` (intentionally empty Stage 1 patch series), `defconfig/kirin9000c-l420x-required.fragment`.
- `dts/huawei/qingyun-l420x/`: DeviceTree/ACPI override documentation for Huawei Qingyun L420x.
- `modules/ion/`: `Kbuild`, `Makefile`, `ion_compat.c` (`SPDX-License-Identifier: GPL-2.0-only`, `MODULE_LICENSE("GPL v2")`).
- `.github/workflows/`: `ci.yml`, `pr-assistant.yml`, `stale.yml`; `.github/CODEOWNERS`.

## 3. Clean-Container Verified Commands & CI Boundary
```bash
make -C "/lib/modules/$(uname -r)/build" M="$PWD/modules/ion" KCFLAGS="-Werror" modules
modinfo modules/ion/ion_compat.ko && make -C "/lib/modules/$(uname -r)/build" M="$PWD/modules/ion" clean
```
- **CI Verifies**: hygiene/DCO gate, Python/shell/GitHub YAML syntax, defconfig fragment validation, `modules/ion` SPDX/license checks, and host-header `-Werror` build/clean of `ion_compat.ko`.
- **CI Does NOT Verify**: full ARM64 kernel builds, stock UOS `5.10.97-arm64-desktop-full` ABI compatibility, `.dtb`/`.aml` compilation, or on-device Huawei Qingyun L420x boot validation.

## 4. Hard Invariants
- **DCO 1.1**: Every commit requires `Signed-off-by: Name <email>` (`git commit -s`); preserve single-branch `main`.
- **License Boundary**: Strictly `GPL-2.0-only` (`LICENSE`). Never mix `Apache-2.0` userspace BSP code into this repository or vice versa.
- **Zero Blobs & Zero Private URLs**: Never commit `Image`, `.ko`, `.dtb`, `.dtbo`, `.aml`, vendor firmware, workstation paths, or private/404 URLs.
- **No Middot Punctuation**: Keep docs, comments, and templates free of middot characters (`U+00B7` and `U+30FB`).
- **Cross-Repo Doc Sync**: On push/PR changes affecting layout, CLI, or status, sync `README.md`/`README.zh-CN.md`, `PaeoniaOS/docs`, `PaeoniaOS/PaeoniaOS`, `PaeoniaOS/devices`, and org profile READMEs.

## 5. Anti-Hallucination & Known Limits
- Building `ion_compat.ko` requires prepared kernel headers (`Makefile` + `Module.symvers`); host runner builds do not prove target UOS `5.10.97` ARM64 module loading.
- Stage 1 runs unmodified stock UOS `5.10.97-arm64-desktop-full`; do not invent missing `.patch` files, `.dts`/`.asl` overlays, or native desktop claims.
- Cite exact repository paths and exit codes; never fabricate hardware test results.

## 6. PR Discipline
- Keep PRs in **Draft** until local checks, clean build verification, DCO sign-off, and cross-repo doc updates are complete.
- Do not insert bare username or team mentions in PR text, templates, or code comments.
- Preserve Scheme 1 single-user `.github/CODEOWNERS` routing (no team entries).
