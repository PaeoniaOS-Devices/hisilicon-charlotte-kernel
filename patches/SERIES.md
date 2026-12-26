**English** | [简体中文](SERIES.zh-CN.md)

# Kernel Patch Series (`patches/`)

## Upstream baseline

- Repository: <https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git>
- Tag: `v5.10.97`
- Commit: `c8ed22bd97d47b7803173c4e2bd3cfd52693cf7f` (annotated tag object: `64b9f9888a14554f55344ec25d1e02e5155f2c4c`)

## Vendor baseline

- Image: UOS `5.10.97-arm64-desktop-full` (HiSilicon Kirin 9000C)
- Board: Huawei Qingyun L420x
- The vendor kernel is a downstream Huawei/HiSilicon tree. The exact source
  commit is not published in the inspected image; `uname -r` reports
  `5.10.97-arm64-desktop-full`.
- The kernel config and DTB were captured from the device for reference only.
  No vendor binaries are stored in this repository.

## Series

**This series is intentionally empty.** The current Stage 1 bring-up runs the
stock vendor kernel unmodified. No kernel patch is applied, so there is no
`0001-*.patch` to export.

The baseline requirements are recorded in
[`defconfig/kirin9000c-l420x-required.fragment`](defconfig/kirin9000c-l420x-required.fragment).
That file is a requirement snapshot, not a delta against the vendor config.

## Adding a patch

When a real kernel change is required:

1. add it as `0001-<short-description>.patch`, then `0002-...`, and so on;
2. keep the upstream and vendor baseline lines above up to date;
3. list the new patch in this file with a one-line purpose;
4. verify that the patch applies to the recorded baseline before opening a PR.

Do not add synthetic or unused patches just to populate this directory.
