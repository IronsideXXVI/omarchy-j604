# Upstream pull requests for the J604 work

Last synced **2026-12-04** from GitHub (`70` merged — `67` across `aurora-silicon/*` + `omacom/*`, plus `2` in `joshuaswarren/omarchy-mlx` and `1` in `chadmed/triforce` — and `74` open across upstream repositories). Every pull request is opened under Dylan Ironside's name, one topic per PR, against each repository's target branch and review rules. Each local carry in `kernel/` and `packages/` is dropped once its upstream PR lands and ships in the official channel.

## Summary by repository (2026-12-04)

| Repository | Merged | Open (Ready) | Open (Draft) |
| --- | ---: | ---: | ---: |
| [aurora-silicon/linux](https://github.com/aurora-silicon/linux) | 45 | 23 | 7 |
| [aurora-silicon/mesa](https://github.com/aurora-silicon/mesa) | 11 | 5 | 4 |
| [aurora-silicon/aura](https://github.com/aurora-silicon/aura) | 4 | 0 | 2 |
| [aurora-silicon/aurora-bless](https://github.com/aurora-silicon/aurora-bless) | 1 | 0 | 0 |
| [omacom/omarchy-mac-pkgs](https://github.com/omacom/omarchy-mac-pkgs) | 4 | 11 | 1 |
| [omacom/omarchy-pkgs](https://github.com/omacom/omarchy-pkgs) | 1 | 5 | 1 |
| [omacom/omarchy](https://github.com/omacom/omarchy) | 0 | 6 | 0 |
| [omacom/omarchy-mac-installer](https://github.com/omacom/omarchy-mac-installer) | 1 | 0 | 0 |
| [omacom/libva-v4l2_request](https://github.com/omacom/libva-v4l2_request) | 0 | 2 | 7 |
| [joshuaswarren/omarchy-mlx](https://github.com/joshuaswarren/omarchy-mlx) | 2 | 0 | 0 |
| [chadmed/triforce](https://github.com/chadmed/triforce) | 1 | 0 | 0 |
| **Total** | **70** | **52** | **22** |

## Merged upstream (70)

| Pull Request | Opened | Updated | Title |
| --- | --- | --- | --- |
| [aurora-silicon/linux#4219](https://github.com/aurora-silicon/linux/pull/4219) | 2026-12-03 | 2026-12-04 | Bluetooth: hci_bcm4377: guard resume BAR accesses against absent or unconfigured PCIe device |
| [aurora-silicon/linux#4194](https://github.com/aurora-silicon/linux/pull/4194) | 2026-12-03 | 2026-12-03 | drm/asahi: g16: provide syncobj wait hint on GPU-bound streams |
| [aurora-silicon/linux#4172](https://github.com/aurora-silicon/linux/pull/4172) | 2026-12-03 | 2026-12-03 | power: supply: macsmc-power: use CHIE=0x08 for force-discharge when available |
| [aurora-silicon/linux#4170](https://github.com/aurora-silicon/linux/pull/4170) | 2026-12-03 | 2026-12-03 | btrfs: expose async discard initial delays in sysfs |
| [aurora-silicon/linux#4062](https://github.com/aurora-silicon/linux/pull/4062) | 2026-12-03 | 2026-12-04 | sched/psi: align avgs_work to timer-wheel bucket boundaries |
| [aurora-silicon/linux#4061](https://github.com/aurora-silicon/linux/pull/4061) | 2026-12-03 | 2026-12-04 | cpuidle: teo: do not count tick wakeups as tick intercepts |
| [aurora-silicon/linux#3993](https://github.com/aurora-silicon/linux/pull/3993) | 2026-12-02 | 2026-12-03 | sched/topology: disable cache-aware LLC aggregation without peer-capacity LLCs |
| [aurora-silicon/linux#3990](https://github.com/aurora-silicon/linux/pull/3990) | 2026-12-02 | 2026-12-04 | drm/asahi: g16: start-full render UMA pool with 5 s idle shrink |
| [aurora-silicon/linux#3969](https://github.com/aurora-silicon/linux/pull/3969) | 2026-12-02 | 2026-12-02 | sched/psi: serialize avgs_work on an ordered 2s-aligned workqueue |
| [aurora-silicon/linux#3951](https://github.com/aurora-silicon/linux/pull/3951) | 2026-12-02 | 2026-12-04 | wifi: brcmfmac: pcie: guard D3 suspend IRQ and verify device presence before resume BAR0 read |
| [aurora-silicon/linux#3950](https://github.com/aurora-silicon/linux/pull/3950) | 2026-12-02 | 2026-12-03 | soc: apple: sleep: fix APCIe auto-PM teardown and BUSY-latch lowering |
| [aurora-silicon/linux#3949](https://github.com/aurora-silicon/linux/pull/3949) | 2026-12-02 | 2026-12-03 | thermal: apple-pmp: collapse two-hop slow poll into single delayed_work |
| [aurora-silicon/linux#3948](https://github.com/aurora-silicon/linux/pull/3948) | 2026-12-02 | 2026-12-02 | sched/fair: prefer lower-capacity idle CPUs in find_new_ilb() |
| [aurora-silicon/linux#3882](https://github.com/aurora-silicon/linux/pull/3882) | 2026-12-02 | 2026-12-03 | soc: apple: clpc: enable on-time idle sampling on T8132 |
| [aurora-silicon/linux#3879](https://github.com/aurora-silicon/linux/pull/3879) | 2026-12-02 | 2026-12-02 | accel/ane: h16: add KUnit regression test for idle gate-close pool recycle |
| [aurora-silicon/linux#3878](https://github.com/aurora-silicon/linux/pull/3878) | 2026-12-02 | 2026-12-02 | cpuidle: teo: allow selecting TEO as default governor |
| [aurora-silicon/linux#3877](https://github.com/aurora-silicon/linux/pull/3877) | 2026-12-02 | 2026-12-02 | random: pace post-init interrupt mixing timer to 10 s |
| [aurora-silicon/linux#3876](https://github.com/aurora-silicon/linux/pull/3876) | 2026-12-02 | 2026-12-02 | sched/psi: coalesce avgs_work timers on system_power_efficient_wq |
| [aurora-silicon/linux#3817](https://github.com/aurora-silicon/linux/pull/3817) | 2026-12-01 | 2026-12-03 | accel/ane: fix H16 ANE cold power-cycle ordering and add PMGR BUSY KUnit test |
| [aurora-silicon/linux#3816](https://github.com/aurora-silicon/linux/pull/3816) | 2026-12-01 | 2026-12-02 | pmdomain: apple: pmgr-pwrstate: enable T8132 storage auto-PM and two-step auto lower |
| [aurora-silicon/linux#2880](https://github.com/aurora-silicon/linux/pull/2880) | 2026-11-22 | 2026-12-02 | ASoC: apple: macaudio: Keep the speaker volumes wherever the sleep lock is taken |
| [aurora-silicon/linux#2878](https://github.com/aurora-silicon/linux/pull/2878) | 2026-11-22 | 2026-12-01 | wifi: brcmfmac: nap 20 ms after a frame instead of 2 s |
| [aurora-silicon/linux#1996](https://github.com/aurora-silicon/linux/pull/1996) | 2026-11-15 | 2026-11-20 | ASoC: tas2764: Bring an SDZ group back from a deep sleep as from power-on |
| [aurora-silicon/linux#1994](https://github.com/aurora-silicon/linux/pull/1994) | 2026-11-15 | 2026-11-22 | media: apple: prores: T8132 (M4) engine, gated by its initialization file |
| [aurora-silicon/linux#1993](https://github.com/aurora-silicon/linux/pull/1993) | 2026-11-15 | 2026-11-21 | iommu: apple-dart: keep a gated DCP's power-up after a deep sleep |
| [aurora-silicon/linux#1968](https://github.com/aurora-silicon/linux/pull/1968) | 2026-11-15 | 2026-11-21 | soc: apple: sleep: name the power words a wake found off |
| [aurora-silicon/linux#1966](https://github.com/aurora-silicon/linux/pull/1966) | 2026-11-15 | 2026-11-21 | soc: apple: sleep: clock back the PCIe ports no host restores after a wake |
| [aurora-silicon/linux#1965](https://github.com/aurora-silicon/linux/pull/1965) | 2026-11-15 | 2026-11-26 | soc: apple: sleep: T8132: stop the SD card reader's port at the commit |
| [aurora-silicon/linux#1961](https://github.com/aurora-silicon/linux/pull/1961) | 2026-11-15 | 2026-11-21 | dmaengine: apple-sio / pmdomain: apple: keep the SIO's domain up until a deep sleep's commit |
| [aurora-silicon/linux#1955](https://github.com/aurora-silicon/linux/pull/1955) | 2026-11-15 | 2026-11-16 | arm64: dts: apple: t8132-j604: publish the SMC's voltage, current and temperature channels |
| [aurora-silicon/linux#1953](https://github.com/aurora-silicon/linux/pull/1953) | 2026-11-15 | 2026-11-21 | arm64: dts: apple: t8132-j604: describe its one fan |
| [aurora-silicon/linux#1936](https://github.com/aurora-silicon/linux/pull/1936) | 2026-11-14 | 2026-11-15 | media: apple: avd: don't overrun the SRAM ring at the counter wrap |
| [aurora-silicon/linux#1932](https://github.com/aurora-silicon/linux/pull/1932) | 2026-11-14 | 2026-11-16 | arm64: dts: apple: t8132-j604: add the ATC PHY CIO calibration |
| [aurora-silicon/linux#1928](https://github.com/aurora-silicon/linux/pull/1928) | 2026-11-14 | 2026-11-16 | arm64: dts: apple: t8132-j604: publish the SMC's power channels |
| [aurora-silicon/linux#1927](https://github.com/aurora-silicon/linux/pull/1927) | 2026-11-14 | 2026-11-15 | iommu: apple-dart: leave a powered-down DCP DART alone in its IRQ handler |
| [aurora-silicon/linux#1924](https://github.com/aurora-silicon/linux/pull/1924) | 2026-11-14 | 2026-11-21 | iio: aop_motion: run the reports only while someone reads them |
| [aurora-silicon/linux#1919](https://github.com/aurora-silicon/linux/pull/1919) | 2026-11-14 | 2026-11-21 | leds: pwm: optional duty cycle range; J604 keyboard light on macOS's scale |
| [aurora-silicon/linux#1918](https://github.com/aurora-silicon/linux/pull/1918) | 2026-11-14 | 2026-11-27 | media: apple: isp: leave the coprocessor control word at power-down |
| [aurora-silicon/linux#1917](https://github.com/aurora-silicon/linux/pull/1917) | 2026-11-14 | 2026-11-21 | t8132: Wi-Fi follows the regulatory country (trivial ccode map) and brcmfmac says which country it runs |
| [aurora-silicon/linux#1895](https://github.com/aurora-silicon/linux/pull/1895) | 2026-11-14 | 2026-11-21 | ASoC: cs42l84: ring-sense plug detection for the J604 |
| [aurora-silicon/linux#1886](https://github.com/aurora-silicon/linux/pull/1886) | 2026-11-14 | 2026-11-14 | arm64: dts: apple: t8132-j604: describe the trackpad actuator |
| [aurora-silicon/linux#1511](https://github.com/aurora-silicon/linux/pull/1511) | 2026-11-11 | 2026-11-11 | media: apple: avd: apply request controls the capture buffers fit |
| [aurora-silicon/linux#1496](https://github.com/aurora-silicon/linux/pull/1496) | 2026-11-10 | 2026-11-12 | arm64: dts: apple: t8132-j604: run the Touch ID sensor in SPI mode 1 |
| [aurora-silicon/linux#1494](https://github.com/aurora-silicon/linux/pull/1494) | 2026-11-10 | 2026-11-12 | arm64: dts: apple: t8132: stop the SIO coprocessor window at its mailbox |
| [aurora-silicon/linux#1392](https://github.com/aurora-silicon/linux/pull/1392) | 2026-11-09 | 2026-11-10 | rust: drm: gpuvm: lock a shared reservation once in exec_lock() |
| [aurora-silicon/mesa#1595](https://github.com/aurora-silicon/mesa/pull/1595) | 2026-12-03 | 2026-12-03 | agx: bound AGX3B compute dynamic load hoisting to occupancy steps |
| [aurora-silicon/mesa#1559](https://github.com/aurora-silicon/mesa/pull/1559) | 2026-12-02 | 2026-12-03 | agx: fuse disjoint shifted ior and masked shifts into imadshl_agx |
| [aurora-silicon/mesa#1497](https://github.com/aurora-silicon/mesa/pull/1497) | 2026-12-01 | 2026-12-02 | agx: canonicalize shared-memory element indices across disjoint ior and imadshl_agx |
| [aurora-silicon/mesa#1496](https://github.com/aurora-silicon/mesa/pull/1496) | 2026-12-01 | 2026-12-02 | agx: sink epilogue defs past high-pressure loops and fold imadshl bitfield slices |
| [aurora-silicon/mesa#1495](https://github.com/aurora-silicon/mesa/pull/1495) | 2026-12-01 | 2026-12-02 | hk,agx: prove uniform compute loop bounds and fold AGX3 bitfield slices |
| [aurora-silicon/mesa#1494](https://github.com/aurora-silicon/mesa/pull/1494) | 2026-12-01 | 2026-12-02 | hk,agx: version aligned robust compute loops on G16G and refine preamble weights |
| [aurora-silicon/mesa#1493](https://github.com/aurora-silicon/mesa/pull/1493) | 2026-12-01 | 2026-12-02 | agx: fold constant-XOR shuffles, enable 16-bit shuffle_xor, and strip redundant late shift masks |
| [aurora-silicon/mesa#1492](https://github.com/aurora-silicon/mesa/pull/1492) | 2026-12-01 | 2026-12-01 | hk,agx: avoid non-power-of-two bound_offset amul splits and prioritize earlier in-flight loads |
| [aurora-silicon/mesa#1483](https://github.com/aurora-silicon/mesa/pull/1483) | 2026-12-01 | 2026-12-02 | asahi: enable native signed byte-to-float conversion on AGX3B |
| [aurora-silicon/mesa#1473](https://github.com/aurora-silicon/mesa/pull/1473) | 2026-12-01 | 2026-12-01 | agx: raise term_upper_bound depth to 5 in analyze_elem_candidate |
| [aurora-silicon/mesa#1472](https://github.com/aurora-silicon/mesa/pull/1472) | 2026-12-01 | 2026-12-02 | hk,agx: vectorize bounded buffer loads on G16G without soft faults |
| [aurora-silicon/aura#423](https://github.com/aurora-silicon/aura/pull/423) | 2026-11-21 | 2026-11-21 | pcie: log a bridge that names another port than its index |
| [aurora-silicon/aura#405](https://github.com/aurora-silicon/aura/pull/405) | 2026-11-20 | 2026-11-21 | pcie: set up each root port's DBI at its own device |
| [aurora-silicon/aura#271](https://github.com/aurora-silicon/aura/pull/271) | 2026-11-16 | 2026-11-27 | usb: dwc3: never handle events inside event handling |
| [aurora-silicon/aura#269](https://github.com/aurora-silicon/aura/pull/269) | 2026-11-15 | 2026-11-29 | memory: report the firmware RO range on every chip that sets CTRR_C |
| [aurora-silicon/aurora-bless#6](https://github.com/aurora-silicon/aurora-bless/pull/6) | 2026-11-14 | 2026-11-17 | apple-nvram: reject v1/v2 input shorter than its headers |
| [omacom/omarchy-mac-pkgs#250](https://github.com/omacom/omarchy-mac-pkgs/pull/250) | 2026-12-03 | 2026-12-03 | omarchy-mac: tune Apple ANS2 NVMe writeback and mq-deadline queue |
| [omacom/omarchy-mac-pkgs#227](https://github.com/omacom/omarchy-mac-pkgs/pull/227) | 2026-12-01 | 2026-12-02 | omarchy-mac: switch mpv default to gpu-next over OpenGL and sync untouched defaults on upgrade |
| [omacom/omarchy-mac-pkgs#132](https://github.com/omacom/omarchy-mac-pkgs/pull/132) | 2026-11-12 | 2026-12-02 | omarchy-mac-boot: dtb-overlays: read the device tree to the end |
| [omacom/omarchy-mac-pkgs#131](https://github.com/omacom/omarchy-mac-pkgs/pull/131) | 2026-11-12 | 2026-12-01 | omarchy-mac: start fprintd after the Touch ID activation, once a node |
| [omacom/omarchy-pkgs#3281](https://github.com/omacom/omarchy-pkgs/pull/3281) | 2026-11-22 | 2026-11-28 | speakersafetyd 3.0.0-1: drop the J504 patch, now upstream |
| [omacom/omarchy-mac-installer#212](https://github.com/omacom/omarchy-mac-installer/pull/212) | 2026-11-10 | 2026-11-22 | Collect M4-family Wi-Fi from the installed macOS (port of aurora-installer 34f90a5) |
| [joshuaswarren/omarchy-mlx#1448](https://github.com/joshuaswarren/omarchy-mlx/pull/1448) | 2026-12-01 | 2026-12-01 | omarchy: enable coalesced GDN, greedy-word, online-rope SDPA, and fast Q4 decode defaults on Apple M4 (G16G) |
| [joshuaswarren/omarchy-mlx#890](https://github.com/joshuaswarren/omarchy-mlx/pull/890) | 2026-11-25 | 2026-11-27 | omarchy: add a G16G (M4) batch work row: 60000 |
| [chadmed/triforce#12](https://github.com/chadmed/triforce/pull/12) | 2026-11-14 | 2026-11-15 | Fix the steering vector phase |

## Open upstream (74: 52 ready, 22 draft)

| Pull Request | Status | Opened | Updated | Title |
| --- | --- | --- | --- | --- |
| [aurora-silicon/linux#4325](https://github.com/aurora-silicon/linux/pull/4325) | ready | 2026-12-04 | 2026-12-04 | pmdomain: apple-pmc: track active display domains in T8132 DVMR registers |
| [aurora-silicon/linux#4308](https://github.com/aurora-silicon/linux/pull/4308) | ready | 2026-12-04 | 2026-12-04 | pmdomain: apple: gfx-tvm: enable T8132 DCS and display TVM domains |
| [aurora-silicon/linux#4307](https://github.com/aurora-silicon/linux/pull/4307) | ready | 2026-12-04 | 2026-12-04 | soc: apple: clpc: toggle T8132 CPM CPG keep-alive with DCS floor |
| [aurora-silicon/linux#4297](https://github.com/aurora-silicon/linux/pull/4297) | ready | 2026-12-04 | 2026-12-04 | drm/apple: m4: expose panel_adaptation sysfs for white-point adaptation |
| [aurora-silicon/linux#4296](https://github.com/aurora-silicon/linux/pull/4296) | ready | 2026-12-04 | 2026-12-04 | pmdomain: apple-pmc: enable T8132 disp0 BWR at probe and preserve across sleep |
| [aurora-silicon/linux#4269](https://github.com/aurora-silicon/linux/pull/4269) | ready | 2026-12-04 | 2026-12-04 | Bluetooth: hci_bcm4377: restore private PCI windows and reboot firmware after power-loss sleep |
| [aurora-silicon/linux#4266](https://github.com/aurora-silicon/linux/pull/4266) | ready | 2026-12-04 | 2026-12-04 | wifi: brcmfmac: pcie: cold-reprobe on s2idle_d0 resume when radio lost power |
| [aurora-silicon/linux#4265](https://github.com/aurora-silicon/linux/pull/4265) | ready | 2026-12-04 | 2026-12-04 | soc: apple: sleep: add T8132 s2idle platform ops |
| [aurora-silicon/linux#4264](https://github.com/aurora-silicon/linux/pull/4264) | ready | 2026-12-04 | 2026-12-04 | usb: typec: tipd: send SSPS S3/S0 across suspend-to-idle |
| [aurora-silicon/linux#4263](https://github.com/aurora-silicon/linux/pull/4263) | ready | 2026-12-04 | 2026-12-04 | soc/ASoC: apple: aop: stop AFK endpoints and quiesce audio during s2idle |
| [aurora-silicon/linux#4262](https://github.com/aurora-silicon/linux/pull/4262) | ready | 2026-12-04 | 2026-12-04 | ASoC: cs42l84: hold codec in reset across suspend-to-idle |
| [aurora-silicon/linux#4220](https://github.com/aurora-silicon/linux/pull/4220) | ready | 2026-12-03 | 2026-12-03 | iommu/apple-dart: restore CIO clock protection state on wake |
| [aurora-silicon/linux#4212](https://github.com/aurora-silicon/linux/pull/4212) | ready | 2026-12-03 | 2026-12-04 | mm/page-writeback: speed up cold upward bandwidth ramp and guard idle collapse |
| [aurora-silicon/linux#4211](https://github.com/aurora-silicon/linux/pull/4211) | ready | 2026-12-03 | 2026-12-04 | media: apple-prores: skip error-detail MMIO reads on normal IRQ completion |
| [aurora-silicon/linux#4193](https://github.com/aurora-silicon/linux/pull/4193) | ready | 2026-12-03 | 2026-12-03 | ASoC: apple: aop-spkr: defer pw1 for idle ring-backed sense capture |
| [aurora-silicon/linux#4192](https://github.com/aurora-silicon/linux/pull/4192) | ready | 2026-12-03 | 2026-12-03 | drm/apple: iomfb_m4: enable Apple Interchange scanout |
| [aurora-silicon/linux#4175](https://github.com/aurora-silicon/linux/pull/4175) | ready | 2026-12-03 | 2026-12-04 | soc: apple: rtkit, drm/apple: iomfb_m4: expose read-only dcp_ioreport debugfs |
| [aurora-silicon/linux#4063](https://github.com/aurora-silicon/linux/pull/4063) | ready | 2026-12-03 | 2026-12-03 | sched/fair: raise misfit rotation interval to 16x base slice |
| [aurora-silicon/linux#3994](https://github.com/aurora-silicon/linux/pull/3994) | ready | 2026-12-02 | 2026-12-04 | thermal: apple-pmp: 200 ms cool slow poll on #3949 + #3766 |
| [aurora-silicon/linux#3988](https://github.com/aurora-silicon/linux/pull/3988) | ready | 2026-12-02 | 2026-12-03 | soc: apple: clpc: add DT-driven all-core window, slow-cluster cap, and J604 sustained power limit |
| [aurora-silicon/linux#3880](https://github.com/aurora-silicon/linux/pull/3880) | ready | 2026-12-02 | 2026-12-04 | drm/apple: m4: settle BLM before entering idle cache on static transitions |
| [aurora-silicon/linux#3766](https://github.com/aurora-silicon/linux/pull/3766) | ready | 2026-12-01 | 2026-12-04 | thermal: apple-pmp: end an idle dark hold early only for GPU work |
| [aurora-silicon/linux#3420](https://github.com/aurora-silicon/linux/pull/3420) | draft | 2026-11-27 | 2026-12-02 | pmdomain: apple: pmc: hold the T8132 DCS and SoC floors while ProRes runs |
| [aurora-silicon/linux#2696](https://github.com/aurora-silicon/linux/pull/2696) | draft | 2026-11-21 | 2026-11-28 | media: apple: avd: Program the T8132 AXI2AF bridge at power-up |
| [aurora-silicon/linux#2020](https://github.com/aurora-silicon/linux/pull/2020) | draft | 2026-11-15 | 2026-11-26 | sched/fair: Treat a task that runs without sleeping on a smaller CPU as misfit |
| [aurora-silicon/linux#1998](https://github.com/aurora-silicon/linux/pull/1998) | ready | 2026-11-15 | 2026-12-03 | PCI: apple: power the J604's empty SD card reader down, as macOS does |
| [aurora-silicon/linux#1995](https://github.com/aurora-silicon/linux/pull/1995) | draft | 2026-11-15 | 2026-11-26 | media: apple: avd: decode 10-bit HEVC into P030 (new V4L2 format) |
| [aurora-silicon/linux#1962](https://github.com/aurora-silicon/linux/pull/1962) | draft | 2026-11-15 | 2026-12-02 | PCI: apple: radio: take the radio SIDs from apple,managed-sids and admit port 2 |
| [aurora-silicon/linux#1959](https://github.com/aurora-silicon/linux/pull/1959) | draft | 2026-11-15 | 2026-11-26 | HID: apple-mtp-haptic: let the click strength be set at run time |
| [aurora-silicon/linux#1894](https://github.com/aurora-silicon/linux/pull/1894) | draft | 2026-11-14 | 2026-11-26 | ASoC: tas2764: J604 amplifier shutdown as macOS does it |
| [aurora-silicon/mesa#1597](https://github.com/aurora-silicon/mesa/pull/1597) | ready | 2026-12-03 | 2026-12-03 | gallium/asahi: keep graphics contexts direct (unwrapped) on G16G |
| [aurora-silicon/mesa#1596](https://github.com/aurora-silicon/mesa/pull/1596) | ready | 2026-12-03 | 2026-12-03 | asahi: keep agx_chip_gen9_extended_compression scoped to G17P |
| [aurora-silicon/mesa#1592](https://github.com/aurora-silicon/mesa/pull/1592) | ready | 2026-12-03 | 2026-12-03 | asahi: enable DRM_FORMAT_MOD_APPLE_INTERCHANGE on G16G |
| [aurora-silicon/mesa#1560](https://github.com/aurora-silicon/mesa/pull/1560) | ready | 2026-12-02 | 2026-12-04 | agx: interleave provably disjoint shared-memory stores before workgroup barriers |
| [aurora-silicon/mesa#1498](https://github.com/aurora-silicon/mesa/pull/1498) | ready | 2026-12-01 | 2026-12-03 | hk: specialize aligned uniform-stride multi-row compute loops on G16G |
| [aurora-silicon/mesa#607](https://github.com/aurora-silicon/mesa/pull/607) | draft | 2026-11-21 | 2026-12-02 | asahi: compile border-free twins on G15G/S/C and G16G (gen-9 descriptors) |
| [aurora-silicon/mesa#606](https://github.com/aurora-silicon/mesa/pull/606) | draft | 2026-11-21 | 2026-12-02 | asahi: evaluate uniform-only G16G fragment arithmetic per draw |
| [aurora-silicon/mesa#605](https://github.com/aurora-silicon/mesa/pull/605) | draft | 2026-11-21 | 2026-12-01 | asahi: G16G blend destination term first, uniform-only arithmetic before the pixel wait |
| [aurora-silicon/mesa#604](https://github.com/aurora-silicon/mesa/pull/604) | draft | 2026-11-21 | 2026-12-01 | asahi: share negative-zero operands for AGX3B uniform clamps |
| [aurora-silicon/aura#447](https://github.com/aurora-silicon/aura/pull/447) | draft | 2026-11-22 | 2026-11-26 | sptm-virt: keep the NV2 and world per-CPU state in the heap |
| [aurora-silicon/aura#266](https://github.com/aurora-silicon/aura/pull/266) | draft | 2026-11-15 | 2026-11-26 | nvme: start a post-M4 ANS from off once, restart soon when the NVMe session needs a reboot |
| [omacom/omarchy-mac-pkgs#251](https://github.com/omacom/omarchy-mac-pkgs/pull/251) | ready | 2026-12-03 | 2026-12-03 | omarchy-mac: tune Apple ANS2 Btrfs async discard and boot-time fstrim |
| [omacom/omarchy-mac-pkgs#246](https://github.com/omacom/omarchy-mac-pkgs/pull/246) | ready | 2026-12-03 | 2026-12-03 | omarchy-mac-boot, omarchy-mac: persist LUKS2 allow-discards and enable fstrim.timer |
| [omacom/omarchy-mac-pkgs#245](https://github.com/omacom/omarchy-mac-pkgs/pull/245) | ready | 2026-12-03 | 2026-12-03 | omarchy-mac: set Apple ISP camera mains frequency from system timezone |
| [omacom/omarchy-mac-pkgs#244](https://github.com/omacom/omarchy-mac-pkgs/pull/244) | ready | 2026-12-03 | 2026-12-03 | omarchy-mac: keep Wi-Fi power save on for Broadcom brcmfmac chips |
| [omacom/omarchy-mac-pkgs#239](https://github.com/omacom/omarchy-mac-pkgs/pull/239) | ready | 2026-12-02 | 2026-12-02 | omarchy-mac: avoid steady-state loginctl and MainPID forks in audio watchdog |
| [omacom/omarchy-mac-pkgs#235](https://github.com/omacom/omarchy-mac-pkgs/pull/235) | ready | 2026-12-01 | 2026-12-02 | omarchy-mac: reduce steady-state idle timer wakeups |
| [omacom/omarchy-mac-pkgs#230](https://github.com/omacom/omarchy-mac-pkgs/pull/230) | ready | 2026-12-01 | 2026-12-02 | omarchy-mac: normalize hidden Asahi DSP mic source to unity |
| [omacom/omarchy-mac-pkgs#229](https://github.com/omacom/omarchy-mac-pkgs/pull/229) | ready | 2026-12-01 | 2026-12-02 | omarchy-mac: restore 5-second audio suspend timeout on J604 |
| [omacom/omarchy-mac-pkgs#143](https://github.com/omacom/omarchy-mac-pkgs/pull/143) | ready | 2026-11-15 | 2026-12-01 | omarchy-mac: give Apple Silicon power profiles the CPU frequency floor |
| [omacom/omarchy-mac-pkgs#142](https://github.com/omacom/omarchy-mac-pkgs/pull/142) | ready | 2026-11-14 | 2026-11-21 | Follow the room light with the keyboard backlight |
| [omacom/omarchy-mac-pkgs#134](https://github.com/omacom/omarchy-mac-pkgs/pull/134) | draft | 2026-11-12 | 2026-12-03 | Name the 14-inch MacBook Pro M4 panel: 10-bit, Display P3 |
| [omacom/omarchy-mac-pkgs#133](https://github.com/omacom/omarchy-mac-pkgs/pull/133) | ready | 2026-11-12 | 2026-11-30 | Wait only for the replayed input events before the passphrase prompt |
| [omacom/omarchy-pkgs#4266](https://github.com/omacom/omarchy-pkgs/pull/4266) | ready | 2026-12-01 | 2026-12-03 | omarchy-mlx 0.7.55-1: bump to v0.7.55 and gate private ICD to M1/M2 GPUs |
| [omacom/omarchy-pkgs#3340](https://github.com/omacom/omarchy-pkgs/pull/3340) | ready | 2026-11-23 | 2026-12-02 | hyprland 0.57.2-13: allocate the blur stencil as a stencil-only texture |
| [omacom/omarchy-pkgs#3259](https://github.com/omacom/omarchy-pkgs/pull/3259) | ready | 2026-11-22 | 2026-12-02 | hyprland 0.57.2-13: render the groupbar gradient textures one pixel wide |
| [omacom/omarchy-pkgs#3180](https://github.com/omacom/omarchy-pkgs/pull/3180) | ready | 2026-11-21 | 2026-12-02 | hyprland: keep wl-output-global-grace.patch from crashing the unit tests |
| [omacom/omarchy-pkgs#3141](https://github.com/omacom/omarchy-pkgs/pull/3141) | ready | 2026-11-20 | 2026-11-20 | aurora-fwextract: keep the M4-family Wi-Fi firmware and camera tuning |
| [omacom/omarchy-pkgs#2758](https://github.com/omacom/omarchy-pkgs/pull/2758) | draft | 2026-11-14 | 2026-12-03 | omarchy-power-profiles-daemon: Apple Silicon CPU profiles as macOS runs them |
| [omacom/omarchy#19590](https://github.com/omacom/omarchy/pull/19590) | ready | 2026-11-20 | 2026-11-22 | Let the balanced CPU floor follow the smallest core |
| [omacom/omarchy#18583](https://github.com/omacom/omarchy/pull/18583) | ready | 2026-11-12 | 2026-11-24 | Keep the keyboard backlight's restore level across a reboot |
| [omacom/omarchy#18582](https://github.com/omacom/omarchy/pull/18582) | ready | 2026-11-12 | 2026-11-17 | Give a built-in panel the monitor settings its platform package names |
| [omacom/omarchy#18228](https://github.com/omacom/omarchy/pull/18228) | ready | 2026-11-09 | 2026-12-03 | Retry the kyber write while a sibling disk switches scheduler |
| [omacom/omarchy#18177](https://github.com/omacom/omarchy/pull/18177) | ready | 2026-11-08 | 2026-12-02 | Let a platform leave keys its keyboards lack out of the keybindings menu |
| [omacom/omarchy#18176](https://github.com/omacom/omarchy/pull/18176) | ready | 2026-11-08 | 2026-11-22 | Blur the Glassy bar from the cached wallpaper blur |
| [omacom/libva-v4l2_request#124](https://github.com/omacom/libva-v4l2_request/pull/124) | draft | 2026-11-22 | 2026-11-22 | tests: do not read the interrupt fixture's pid file half written |
| [omacom/libva-v4l2_request#123](https://github.com/omacom/libva-v4l2_request/pull/123) | draft | 2026-11-22 | 2026-11-22 | tests: let resource-campaign accept heap growth the allocator accounts for |
| [omacom/libva-v4l2_request#122](https://github.com/omacom/libva-v4l2_request/pull/122) | draft | 2026-11-22 | 2026-11-22 | ci: lower vm.mmap_rnd_bits for the 20.04 sanitizer job |
| [omacom/libva-v4l2_request#121](https://github.com/omacom/libva-v4l2_request/pull/121) | draft | 2026-11-22 | 2026-11-22 | ci: strip the project prefix from meson test --list |
| [omacom/libva-v4l2_request#120](https://github.com/omacom/libva-v4l2_request/pull/120) | draft | 2026-11-22 | 2026-11-22 | ci: give cppcheck libva's va_version.h |
| [omacom/libva-v4l2_request#118](https://github.com/omacom/libva-v4l2_request/pull/118) | draft | 2026-11-22 | 2026-11-22 | context: when every rebind spare is busy, wait for the first to free |
| [omacom/libva-v4l2_request#117](https://github.com/omacom/libva-v4l2_request/pull/117) | ready | 2026-11-22 | 2026-11-22 | context: decode into an idle CAPTURE buffer instead of waiting on a busy surface |
| [omacom/libva-v4l2_request#116](https://github.com/omacom/libva-v4l2_request/pull/116) | ready | 2026-11-21 | 2026-11-24 | ci: pin the x86_64 jobs to ubuntu-24.04 |
| [omacom/libva-v4l2_request#115](https://github.com/omacom/libva-v4l2_request/pull/115) | draft | 2026-11-16 | 2026-11-24 | encode: H.264/HEVC on V4L2 stateful encoders, packed sequence header for H.264 only |

## Related upstream issues & upstreamed work

- [omacom/linux-aurora#432](https://github.com/omacom/linux-aurora/issues/432): J604 test results and bring-up tracking issue.
- [omacom/omarchy-pkgs#4281](https://github.com/omacom/omarchy-pkgs/pull/4281) (merged 2026-12-02, Marcelo Alcantara): `aurora-audio 4.1.aurora4-1` landed J604 speaker and protection profiles upstream, superseding our `#4265` packaging PR.
- [omacom/omarchy#18229](https://github.com/omacom/omarchy/issues/18229) & [omacom/omarchy-mac-pkgs#66](https://github.com/omacom/omarchy-mac-pkgs/issues/66): `/etc/mpv/mpv.conf` ownership and Apple Silicon hardware-decode defaults (addressed via [omacom/omarchy-mac-pkgs#227](https://github.com/omacom/omarchy-mac-pkgs/pull/227), merged 2026-12-02).
- Earlier G16G fragment-compiler PRs originally filed against `omacom/mesa` (`#48`–`#51`) were closed and moved upstream to `aurora-silicon/mesa` (`#604`–`#607`).
- `aurora-silicon/mesa#1593` (G16G 1D native CDM bit 19) and `aurora-silicon/mesa#1594` (G16G write-combined command memory) were closed on 2026-12-03 after isolated J773g A/B testing showed no compute gain above noise (and `#1594` failed `Q4_K_M` output determinism on J773g); `aurora-silicon/linux#3819` (`drm/apple` nonblocking commits on `system_highpri_wq`) was closed on 2026-12-03 after review confirmed it is no longer needed; `aurora-silicon/linux#3881` (`apple-mcc` DRAMCFG fast mode) was closed unmerged on 2026-12-02 after J604 A/B testing showed negligible `-0.19 ns` impact; `omacom/omarchy-mac-pkgs#147` (`udev` settle before `speakersafetyd`) was closed on 2026-12-02 after hardware testing showed udev drains before `snd-soc`.
- `libfprint-git` Touch ID v5 Secure Enclave support and `libva-v4l2_request-avd` `aurora_drv_video.so` alias have both shipped in the official `omacom/omarchy-pkgs` packages and are no longer carried locally.
- PipeWire `1:1.6.11-2.604` (`packages/pipewire/`, `filter-graph.c` idempotent `softVolumes` fix) is carried locally on J604 while preparing the upstream freedesktop GitLab merge request.

## Upstreaming policy

- **One topic per pull request**, scoped cleanly with unit/KUnit tests and J604 hardware measurements.
- **Carry when needed, drop when merged**: each local carry uses a clean local `pkgrel` on top of the official recipe so official updates supersede it naturally once merged.
- **Preserve authorship**: third-party patches carried ahead of a rebase retain their original `From:` authors and `Signed-off-by:` trailers (see [`CREDITS.md`](CREDITS.md)).
