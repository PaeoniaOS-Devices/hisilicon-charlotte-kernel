**English** | [简体中文](README.zh-CN.md)

# Kernel Patches & Config Fragments (`patches/`)

Store ordered `GPL-2.0-only` kernel patches (`0001-*.patch`) and Kconfig
fragments (`*.fragment`) targeting the `Kirin 9000C` Linux baseline.

- [`SERIES.md`](SERIES.md) records the upstream kernel repository, tag and
  commit, the vendor baseline, and the current patch order.
- [`defconfig/kirin9000c-l420x-required.fragment`](defconfig/kirin9000c-l420x-required.fragment)
  records the baseline options required by the OpenHarmony userland.

The current Stage 1 series is intentionally empty: the port runs the stock UOS
`5.10.97-arm64-desktop-full` vendor kernel unmodified. Do not add synthetic or
unused patches.
