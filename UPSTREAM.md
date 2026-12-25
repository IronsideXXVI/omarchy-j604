# Upstream pull requests for the J604 work

Last synced **2026-12-25** from GitHub (`137` merged and `69` open — `63` ready, `6` draft — across upstream repositories; plus upstream `aurora-silicon/aurora-installer#360` commit `71205759c028` carried in `aurora-fwextract`). Every pull request is opened under Dylan Ironside's name, one topic per PR, against each repository's target branch and review rules. Each local carry in `kernel/` and `packages/` is dropped once its upstream PR lands and ships in the official `stable` channel.

## Summary by repository (2026-12-25)

| Repository | Merged | Open (Ready) | Open (Draft) |
| --- | ---: | ---: | ---: |
| [aurora-silicon/linux](https://github.com/aurora-silicon/linux) | 95 | 14 | 3 |
| [aurora-silicon/mesa](https://github.com/aurora-silicon/mesa) | 17 | 0 | 0 |
| [aurora-silicon/aura](https://github.com/aurora-silicon/aura) | 6 | 2 | 1 |
| [aurora-silicon/avd-fw](https://github.com/aurora-silicon/avd-fw) | 1 | 0 | 0 |
| [aurora-silicon/aurora-bless](https://github.com/aurora-silicon/aurora-bless) | 1 | 0 | 0 |
| [omacom/omarchy-mac-pkgs](https://github.com/omacom/omarchy-mac-pkgs) | 10 | 9 | 1 |
| [omacom/omarchy-pkgs](https://github.com/omacom/omarchy-pkgs) | 3 | 10 | 0 |
| [omacom/omarchy](https://github.com/omacom/omarchy) | 0 | 10 | 0 |
| [omacom/omarchy-mac-installer](https://github.com/omacom/omarchy-mac-installer) | 1 | 0 | 0 |
| [omacom/libva-v4l2_request](https://github.com/omacom/libva-v4l2_request) | 0 | 13 | 1 |
| [omacom/folio](https://github.com/omacom/folio) | 0 | 1 | 0 |
| [joshuaswarren/omarchy-mlx](https://github.com/joshuaswarren/omarchy-mlx) | 2 | 0 | 0 |
| [chadmed/triforce](https://github.com/chadmed/triforce) | 1 | 0 | 0 |
| [ammen99/wf-recorder](https://github.com/ammen99/wf-recorder) | 0 | 1 | 0 |
| [basecamp/omarchy-basecamp-plugin](https://github.com/basecamp/omarchy-basecamp-plugin) | 0 | 2 | 0 |
| [basecamp/omarchy-hey-plugin](https://github.com/basecamp/omarchy-hey-plugin) | 0 | 1 | 0 |
| **Total** | **137** | **63** | **6** |

## Merged upstream (137)

| Pull Request | Opened | Merged | Title |
| --- | --- | --- | --- |
| [aurora-silicon/linux#7805](https://github.com/aurora-silicon/linux/pull/7805) | 2026-12-23 | 2026-12-23 | arm64: dts: apple: t8132-j604: declare SMC sleep-wake-type and sleep-pmvc |
| [aurora-silicon/linux#6309](https://github.com/aurora-silicon/linux/pull/6309) | 2026-12-15 | 2026-12-15 | media: apple: isp: wire T8132 PMP clock and bandwidth scratch registers |
| [aurora-silicon/linux#6308](https://github.com/aurora-silicon/linux/pull/6308) | 2026-12-15 | 2026-12-15 | media: apple: ave: qualify the T8132 25G83 MCTF layout on DART stream 15 |
| [aurora-silicon/linux#6160](https://github.com/aurora-silicon/linux/pull/6160) | 2026-12-14 | 2026-12-15 | soc: apple: sleep: allow MTP.DOCK.CHANNELS.AP0.IRQ on lid-closed dark wakes |
| [aurora-silicon/linux#6010](https://github.com/aurora-silicon/linux/pull/6010) | 2026-12-13 | 2026-12-15 | drm/apple: iomfb_m4: handle D594 backlight enable and hold EDR across power cycles |
| [aurora-silicon/linux#5617](https://github.com/aurora-silicon/linux/pull/5617) | 2026-12-11 | 2026-12-13 | soc/drm/mfd: apple: fix display power-off and pmVC unwind on refused sleep |
| [aurora-silicon/linux#5486](https://github.com/aurora-silicon/linux/pull/5486) | 2026-12-10 | 2026-12-10 | accel/ane: h16: configure peer mcache DSID once per firmware boot |
| [aurora-silicon/linux#5485](https://github.com/aurora-silicon/linux/pull/5485) | 2026-12-10 | 2026-12-10 | media: apple: isp: offer optional 1080p60 on T8132 with 30 fps default, fix Desk View MLVNR |
| [aurora-silicon/linux#5483](https://github.com/aurora-silicon/linux/pull/5483) | 2026-12-10 | 2026-12-10 | arm64: dts: apple: isp-imx958: add full-sensor 3040x2880 NV12 preset |
| [aurora-silicon/linux#5263](https://github.com/aurora-silicon/linux/pull/5263) | 2026-12-09 | 2026-12-10 | pmdomain: apple: pmp-report & t8132: wire media PMP report domains and SoC floor |
| [aurora-silicon/linux#5255](https://github.com/aurora-silicon/linux/pull/5255) | 2026-12-09 | 2026-12-10 | edac: apple_soc_edac: decode T8132 NI error status registers |
| [aurora-silicon/linux#5244](https://github.com/aurora-silicon/linux/pull/5244) | 2026-12-09 | 2026-12-10 | media: apple: avd: load the tier 1 firmware on T8132 |
| [aurora-silicon/linux#5238](https://github.com/aurora-silicon/linux/pull/5238) | 2026-12-09 | 2026-12-10 | drm/apple: panel EDID: fall back for single high-clock timings (>655.35 MHz) |
| [aurora-silicon/linux#5065](https://github.com/aurora-silicon/linux/pull/5065) | 2026-12-07 | 2026-12-07 | ASoC: cs42l84: clear sleep_reset before resume DCID and tighten sleep restore |
| [aurora-silicon/linux#5058](https://github.com/aurora-silicon/linux/pull/5058) | 2026-12-07 | 2026-12-07 | drm/apple: m4: omit BL_CORE_SUSPENDRESUME to fix resume 0-nit backlight race |
| [aurora-silicon/linux#4980](https://github.com/aurora-silicon/linux/pull/4980) | 2026-12-07 | 2026-12-07 | drm/apple: admit macOS 27.2.1 (26B131) T8132 DCP UUID |
| [aurora-silicon/linux#4778](https://github.com/aurora-silicon/linux/pull/4778) | 2026-12-06 | 2026-12-06 | media: apple: isp: register Desk View as a second V4L2 video device |
| [aurora-silicon/linux#4776](https://github.com/aurora-silicon/linux/pull/4776) | 2026-12-06 | 2026-12-06 | soc: apple: sleep: step down T8132 AMCC1 planes and DCS channels |
| [aurora-silicon/linux#4766](https://github.com/aurora-silicon/linux/pull/4766) | 2026-12-06 | 2026-12-06 | pmdomain: apple: gfx-tvm: enable T8132 SoC TVM domain |
| [aurora-silicon/linux#4718](https://github.com/aurora-silicon/linux/pull/4718) | 2026-12-06 | 2026-12-07 | media: apple: isp / accel/ane: enable MLVNR on T8132 (J604) and bound empty peer IRQs |
| [aurora-silicon/linux#4396](https://github.com/aurora-silicon/linux/pull/4396) | 2026-12-05 | 2026-12-05 | nvme: apple: power off T8132 ANS and APCIe during suspend-to-idle |
| [aurora-silicon/linux#4395](https://github.com/aurora-silicon/linux/pull/4395) | 2026-12-05 | 2026-12-05 | soc: apple: sleep: clear T8132 post-deep PMGR domain leak and gate extra s2idle words |
| [aurora-silicon/linux#4394](https://github.com/aurora-silicon/linux/pull/4394) | 2026-12-05 | 2026-12-05 | usb: dwc3: apple: stop idle USB controllers during suspend-to-idle |
| [aurora-silicon/linux#4393](https://github.com/aurora-silicon/linux/pull/4393) | 2026-12-05 | 2026-12-05 | soc: apple: mcc: power off T8132 SLC planes during suspend-to-idle |
| [aurora-silicon/linux#4380](https://github.com/aurora-silicon/linux/pull/4380) | 2026-12-04 | 2026-12-05 | soc/ASoC: apple: aop: serialize EPIC calls per endpoint and avoid cascading spkr timeouts |
| [aurora-silicon/linux#4356](https://github.com/aurora-silicon/linux/pull/4356) | 2026-12-04 | 2026-12-04 | soc: apple: clpc: reset cluster ceilings and power reading on low-power toggle |
| [aurora-silicon/linux#4351](https://github.com/aurora-silicon/linux/pull/4351) | 2026-12-04 | 2026-12-04 | soc: apple: mcc: enable T8132 DCS dynamic power gating |
| [aurora-silicon/linux#4325](https://github.com/aurora-silicon/linux/pull/4325) | 2026-12-04 | 2026-12-05 | pmdomain: apple-pmc: track active display domains in T8132 DVMR registers |
| [aurora-silicon/linux#4308](https://github.com/aurora-silicon/linux/pull/4308) | 2026-12-04 | 2026-12-05 | pmdomain: apple: gfx-tvm: enable T8132 DCS and display TVM domains |
| [aurora-silicon/linux#4307](https://github.com/aurora-silicon/linux/pull/4307) | 2026-12-04 | 2026-12-05 | soc: apple: clpc: toggle T8132 CPM CPG keep-alive with DCS floor |
| [aurora-silicon/linux#4297](https://github.com/aurora-silicon/linux/pull/4297) | 2026-12-04 | 2026-12-05 | drm/apple: m4: expose panel_adaptation sysfs for white-point adaptation |
| [aurora-silicon/linux#4296](https://github.com/aurora-silicon/linux/pull/4296) | 2026-12-04 | 2026-12-05 | pmdomain: apple-pmc: enable T8132 disp0 BWR at probe and preserve across sleep |
| [aurora-silicon/linux#4269](https://github.com/aurora-silicon/linux/pull/4269) | 2026-12-04 | 2026-12-05 | Bluetooth: hci_bcm4377: restore private PCI windows and reboot firmware after power-loss sleep |
| [aurora-silicon/linux#4266](https://github.com/aurora-silicon/linux/pull/4266) | 2026-12-04 | 2026-12-04 | wifi: brcmfmac: pcie: cold-reprobe on s2idle_d0 resume when radio lost power |
| [aurora-silicon/linux#4265](https://github.com/aurora-silicon/linux/pull/4265) | 2026-12-04 | 2026-12-05 | soc: apple: sleep: add T8132 s2idle platform ops |
| [aurora-silicon/linux#4264](https://github.com/aurora-silicon/linux/pull/4264) | 2026-12-04 | 2026-12-05 | usb: typec: tipd: send SSPS S3/S0 across suspend-to-idle |
| [aurora-silicon/linux#4263](https://github.com/aurora-silicon/linux/pull/4263) | 2026-12-04 | 2026-12-05 | soc/ASoC: apple: aop: stop AFK endpoints and quiesce audio during s2idle |
| [aurora-silicon/linux#4262](https://github.com/aurora-silicon/linux/pull/4262) | 2026-12-04 | 2026-12-05 | ASoC: cs42l84: hold codec in reset across suspend-to-idle |
| [aurora-silicon/linux#4220](https://github.com/aurora-silicon/linux/pull/4220) | 2026-12-03 | 2026-12-05 | iommu/apple-dart: restore CIO clock protection state on wake |
| [aurora-silicon/linux#4219](https://github.com/aurora-silicon/linux/pull/4219) | 2026-12-03 | 2026-12-04 | Bluetooth: hci_bcm4377: guard resume BAR accesses against absent or unconfigured PCIe device |
| [aurora-silicon/linux#4212](https://github.com/aurora-silicon/linux/pull/4212) | 2026-12-03 | 2026-12-04 | mm/page-writeback: speed up cold upward bandwidth ramp and guard idle collapse |
| [aurora-silicon/linux#4211](https://github.com/aurora-silicon/linux/pull/4211) | 2026-12-03 | 2026-12-04 | media: apple-prores: skip error-detail MMIO reads on normal IRQ completion |
| [aurora-silicon/linux#4194](https://github.com/aurora-silicon/linux/pull/4194) | 2026-12-03 | 2026-12-03 | drm/asahi: g16: provide syncobj wait hint on GPU-bound streams |
| [aurora-silicon/linux#4193](https://github.com/aurora-silicon/linux/pull/4193) | 2026-12-03 | 2026-12-05 | ASoC: apple: aop-spkr: defer pw1 for idle ring-backed sense capture |
| [aurora-silicon/linux#4192](https://github.com/aurora-silicon/linux/pull/4192) | 2026-12-03 | 2026-12-07 | drm/apple: iomfb_m4: enable Apple Interchange scanout |
| [aurora-silicon/linux#4175](https://github.com/aurora-silicon/linux/pull/4175) | 2026-12-03 | 2026-12-05 | soc: apple: rtkit, drm/apple: iomfb_m4: expose read-only dcp_ioreport debugfs |
| [aurora-silicon/linux#4172](https://github.com/aurora-silicon/linux/pull/4172) | 2026-12-03 | 2026-12-03 | power: supply: macsmc-power: use CHIE=0x08 for force-discharge when available |
| [aurora-silicon/linux#4170](https://github.com/aurora-silicon/linux/pull/4170) | 2026-12-03 | 2026-12-03 | btrfs: expose async discard initial delays in sysfs |
| [aurora-silicon/linux#4062](https://github.com/aurora-silicon/linux/pull/4062) | 2026-12-03 | 2026-12-04 | sched/psi: align avgs_work to timer-wheel bucket boundaries |
| [aurora-silicon/linux#4061](https://github.com/aurora-silicon/linux/pull/4061) | 2026-12-03 | 2026-12-04 | cpuidle: teo: do not count tick wakeups as tick intercepts |
| [aurora-silicon/linux#3993](https://github.com/aurora-silicon/linux/pull/3993) | 2026-12-02 | 2026-12-03 | sched/topology: disable cache-aware LLC aggregation without peer-capacity LLCs |
| [aurora-silicon/linux#3990](https://github.com/aurora-silicon/linux/pull/3990) | 2026-12-02 | 2026-12-04 | drm/asahi: g16: start-full render UMA pool with 5 s idle shrink |
| [aurora-silicon/linux#3988](https://github.com/aurora-silicon/linux/pull/3988) | 2026-12-02 | 2026-12-13 | soc: apple: clpc: add DT-driven all-core window, slow-cluster cap, and J604 sustained power limit |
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
| [aurora-silicon/linux#3766](https://github.com/aurora-silicon/linux/pull/3766) | 2026-12-01 | 2026-12-05 | thermal: apple-pmp: end an idle dark hold early only for GPU work |
| [aurora-silicon/linux#3420](https://github.com/aurora-silicon/linux/pull/3420) | 2026-11-27 | 2026-12-13 | pmdomain: apple: pmc: hold the T8132 DCS and SoC floors while ProRes runs |
| [aurora-silicon/linux#2880](https://github.com/aurora-silicon/linux/pull/2880) | 2026-11-22 | 2026-12-02 | ASoC: apple: macaudio: Keep the speaker volumes wherever the sleep lock is taken |
| [aurora-silicon/linux#2878](https://github.com/aurora-silicon/linux/pull/2878) | 2026-11-22 | 2026-12-01 | wifi: brcmfmac: nap 20 ms after a frame instead of 2 s |
| [aurora-silicon/linux#1996](https://github.com/aurora-silicon/linux/pull/1996) | 2026-11-15 | 2026-11-20 | ASoC: tas2764: Bring an SDZ group back from a deep sleep as from power-on |
| [aurora-silicon/linux#1994](https://github.com/aurora-silicon/linux/pull/1994) | 2026-11-15 | 2026-11-22 | media: apple: prores: T8132 (M4) engine, gated by its initialization file |
| [aurora-silicon/linux#1993](https://github.com/aurora-silicon/linux/pull/1993) | 2026-11-15 | 2026-11-21 | iommu: apple-dart: keep a gated DCP's power-up after a deep sleep |
| [aurora-silicon/linux#1968](https://github.com/aurora-silicon/linux/pull/1968) | 2026-11-15 | 2026-11-21 | soc: apple: sleep: name the power words a wake found off |
| [aurora-silicon/linux#1966](https://github.com/aurora-silicon/linux/pull/1966) | 2026-11-15 | 2026-11-21 | soc: apple: sleep: clock back the PCIe ports no host restores after a wake |
| [aurora-silicon/linux#1965](https://github.com/aurora-silicon/linux/pull/1965) | 2026-11-15 | 2026-11-26 | soc: apple: sleep: T8132: stop the SD card reader's port at the commit |
| [aurora-silicon/linux#1962](https://github.com/aurora-silicon/linux/pull/1962) | 2026-11-15 | 2026-12-13 | PCI: apple: radio: take the radio SIDs from apple,managed-sids and admit port 2 |
| [aurora-silicon/linux#1961](https://github.com/aurora-silicon/linux/pull/1961) | 2026-11-15 | 2026-11-21 | dmaengine: apple-sio / pmdomain: apple: keep the SIO's domain up until a deep sleep's commit |
| [aurora-silicon/linux#1959](https://github.com/aurora-silicon/linux/pull/1959) | 2026-11-15 | 2026-12-05 | HID: apple-mtp-haptic: let the click strength be set at run time |
| [aurora-silicon/linux#1955](https://github.com/aurora-silicon/linux/pull/1955) | 2026-11-15 | 2026-11-16 | arm64: dts: apple: t8132-j604: publish the SMC's voltage, current and temperature channels |
| [aurora-silicon/linux#1953](https://github.com/aurora-silicon/linux/pull/1953) | 2026-11-15 | 2026-11-21 | arm64: dts: apple: t8132-j604: describe its one fan |
| [aurora-silicon/linux#1936](https://github.com/aurora-silicon/linux/pull/1936) | 2026-11-14 | 2026-11-15 | media: apple: avd: don't overrun the SRAM ring at the counter wrap |
| [aurora-silicon/linux#1932](https://github.com/aurora-silicon/linux/pull/1932) | 2026-11-14 | 2026-11-16 | arm64: dts: apple: t8132-j604: add the ATC PHY CIO calibration |
| [aurora-silicon/linux#1928](https://github.com/aurora-silicon/linux/pull/1928) | 2026-11-14 | 2026-11-16 | arm64: dts: apple: t8132-j604: publish the SMC's power channels |
| [aurora-silicon/linux#1927](https://github.com/aurora-silicon/linux/pull/1927) | 2026-11-14 | 2026-11-15 | iommu: apple-dart: leave a powered-down DCP DART alone in its IRQ handler |
| [aurora-silicon/linux#1924](https://github.com/aurora-silicon/linux/pull/1924) | 2026-11-14 | 2026-11-21 | iio: aop_motion: run the reports only while someone reads them |
| [aurora-silicon/linux#1919](https://github.com/aurora-silicon/linux/pull/1919) | 2026-11-14 | 2026-11-21 | leds: pwm: optional duty cycle range; J604 keyboard light on macOS's scale |
| [aurora-silicon/linux#1918](https://github.com/aurora-silicon/linux/pull/1918) | 2026-11-14 | 2026-11-21 | media: apple: isp: leave the coprocessor control word at power-down |
| [aurora-silicon/linux#1917](https://github.com/aurora-silicon/linux/pull/1917) | 2026-11-14 | 2026-11-21 | t8132: Wi-Fi follows the regulatory country (trivial ccode map) and brcmfmac says which country it runs |
| [aurora-silicon/linux#1895](https://github.com/aurora-silicon/linux/pull/1895) | 2026-11-14 | 2026-11-21 | ASoC: cs42l84: ring-sense plug detection for the J604 |
| [aurora-silicon/linux#1894](https://github.com/aurora-silicon/linux/pull/1894) | 2026-11-14 | 2026-12-13 | ASoC: tas2764: J604 amplifier shutdown as macOS does it |
| [aurora-silicon/linux#1886](https://github.com/aurora-silicon/linux/pull/1886) | 2026-11-14 | 2026-11-14 | arm64: dts: apple: t8132-j604: describe the trackpad actuator |
| [aurora-silicon/linux#1511](https://github.com/aurora-silicon/linux/pull/1511) | 2026-11-11 | 2026-11-11 | media: apple: avd: apply request controls the capture buffers fit |
| [aurora-silicon/linux#1496](https://github.com/aurora-silicon/linux/pull/1496) | 2026-11-10 | 2026-11-12 | arm64: dts: apple: t8132-j604: run the Touch ID sensor in SPI mode 1 |
| [aurora-silicon/linux#1494](https://github.com/aurora-silicon/linux/pull/1494) | 2026-11-10 | 2026-11-12 | arm64: dts: apple: t8132: stop the SIO coprocessor window at its mailbox |
| [aurora-silicon/linux#1392](https://github.com/aurora-silicon/linux/pull/1392) | 2026-11-09 | 2026-11-10 | rust: drm: gpuvm: lock a shared reservation once in exec_lock() |
| [aurora-silicon/mesa#1595](https://github.com/aurora-silicon/mesa/pull/1595) | 2026-12-03 | 2026-12-03 | agx: bound AGX3B compute dynamic load hoisting to occupancy steps |
| [aurora-silicon/mesa#1592](https://github.com/aurora-silicon/mesa/pull/1592) | 2026-12-03 | 2026-12-05 | asahi: enable DRM_FORMAT_MOD_APPLE_INTERCHANGE on G16G |
| [aurora-silicon/mesa#1559](https://github.com/aurora-silicon/mesa/pull/1559) | 2026-12-02 | 2026-12-03 | agx: fuse disjoint shifted ior and masked shifts into imadshl_agx |
| [aurora-silicon/mesa#1498](https://github.com/aurora-silicon/mesa/pull/1498) | 2026-12-01 | 2026-12-08 | borealis: specialize aligned uniform-stride multi-row compute loops |
| [aurora-silicon/mesa#1497](https://github.com/aurora-silicon/mesa/pull/1497) | 2026-12-01 | 2026-12-02 | agx: canonicalize shared-memory element indices across disjoint ior and imadshl_agx |
| [aurora-silicon/mesa#1496](https://github.com/aurora-silicon/mesa/pull/1496) | 2026-12-01 | 2026-12-02 | agx: sink epilogue defs past high-pressure loops and fold imadshl bitfield slices |
| [aurora-silicon/mesa#1495](https://github.com/aurora-silicon/mesa/pull/1495) | 2026-12-01 | 2026-12-02 | hk,agx: prove uniform compute loop bounds and fold AGX3 bitfield slices |
| [aurora-silicon/mesa#1494](https://github.com/aurora-silicon/mesa/pull/1494) | 2026-12-01 | 2026-12-02 | hk,agx: version aligned robust compute loops on G16G and refine preamble weights |
| [aurora-silicon/mesa#1493](https://github.com/aurora-silicon/mesa/pull/1493) | 2026-12-01 | 2026-12-02 | agx: fold constant-XOR shuffles, enable 16-bit shuffle_xor, and strip redundant late shift masks |
| [aurora-silicon/mesa#1492](https://github.com/aurora-silicon/mesa/pull/1492) | 2026-12-01 | 2026-12-01 | hk,agx: avoid non-power-of-two bound_offset amul splits and prioritize earlier in-flight loads |
| [aurora-silicon/mesa#1483](https://github.com/aurora-silicon/mesa/pull/1483) | 2026-12-01 | 2026-12-02 | asahi: enable native signed byte-to-float conversion on AGX3B |
| [aurora-silicon/mesa#1473](https://github.com/aurora-silicon/mesa/pull/1473) | 2026-12-01 | 2026-12-01 | agx: raise term_upper_bound depth to 5 in analyze_elem_candidate |
| [aurora-silicon/mesa#1472](https://github.com/aurora-silicon/mesa/pull/1472) | 2026-12-01 | 2026-12-02 | hk,agx: vectorize bounded buffer loads on G16G without soft faults |
| [aurora-silicon/mesa#607](https://github.com/aurora-silicon/mesa/pull/607) | 2026-11-21 | 2026-12-14 | hk: guard lazy custom-border twins per layout on native AGX3 and M5 |
| [aurora-silicon/mesa#606](https://github.com/aurora-silicon/mesa/pull/606) | 2026-11-21 | 2026-12-14 | asahi: evaluate uniform-only G16G fragment arithmetic per draw |
| [aurora-silicon/mesa#605](https://github.com/aurora-silicon/mesa/pull/605) | 2026-11-21 | 2026-12-13 | asahi: G16G blend destination term first, uniform-only arithmetic before the pixel wait |
| [aurora-silicon/mesa#604](https://github.com/aurora-silicon/mesa/pull/604) | 2026-11-21 | 2026-12-14 | asahi: share negative-zero operands for AGX3B uniform clamps |
| [aurora-silicon/aura#1033](https://github.com/aurora-silicon/aura/pull/1033) | 2026-12-23 | 2026-12-24 | smp: index the T8132 CPU_START status mask by cpu-id |
| [aurora-silicon/aura#447](https://github.com/aurora-silicon/aura/pull/447) | 2026-11-22 | 2026-12-15 | sptm-virt: keep the NV2 and world per-CPU state in the heap |
| [aurora-silicon/aura#423](https://github.com/aurora-silicon/aura/pull/423) | 2026-11-21 | 2026-11-21 | pcie: log a bridge that names another port than its index |
| [aurora-silicon/aura#405](https://github.com/aurora-silicon/aura/pull/405) | 2026-11-20 | 2026-11-21 | pcie: set up each root port's DBI at its own device |
| [aurora-silicon/aura#271](https://github.com/aurora-silicon/aura/pull/271) | 2026-11-16 | 2026-11-27 | usb: dwc3: never handle events inside event handling |
| [aurora-silicon/aura#269](https://github.com/aurora-silicon/aura/pull/269) | 2026-11-15 | 2026-11-29 | memory: report the firmware RO range on every chip that sets CTRR_C |
| [aurora-silicon/avd-fw#12](https://github.com/aurora-silicon/avd-fw/pull/12) | 2026-12-06 | 2026-12-06 | queue: v5 tier 1 (T8132) SRAM aperture is +0x94000 |
| [aurora-silicon/aurora-bless#6](https://github.com/aurora-silicon/aurora-bless/pull/6) | 2026-11-14 | 2026-11-17 | apple-nvram: reject v1/v2 input shorter than its headers |
| [omacom/omarchy-mac-pkgs#313](https://github.com/omacom/omarchy-mac-pkgs/pull/313) | 2026-12-13 | 2026-12-23 | omarchy-mac: match Apple<chassis>Mic cards in omarchy-audio-asahi-mic-map |
| [omacom/omarchy-mac-pkgs#288](https://github.com/omacom/omarchy-mac-pkgs/pull/288) | 2026-12-08 | 2026-12-23 | omarchy-mac: offer Touch ID on the 14-inch M4 MacBook Pro (J604) |
| [omacom/omarchy-mac-pkgs#250](https://github.com/omacom/omarchy-mac-pkgs/pull/250) | 2026-12-03 | 2026-12-03 | omarchy-mac: tune Apple ANS2 NVMe writeback and mq-deadline queue |
| [omacom/omarchy-mac-pkgs#235](https://github.com/omacom/omarchy-mac-pkgs/pull/235) | 2026-12-01 | 2026-12-06 | omarchy-mac: reduce steady-state idle timer wakeups |
| [omacom/omarchy-mac-pkgs#229](https://github.com/omacom/omarchy-mac-pkgs/pull/229) | 2026-12-01 | 2026-12-06 | omarchy-mac: restore 5-second audio suspend timeout on J604 |
| [omacom/omarchy-mac-pkgs#227](https://github.com/omacom/omarchy-mac-pkgs/pull/227) | 2026-12-01 | 2026-12-02 | omarchy-mac: switch mpv default to gpu-next over OpenGL and sync untouched defaults on upgrade |
| [omacom/omarchy-mac-pkgs#143](https://github.com/omacom/omarchy-mac-pkgs/pull/143) | 2026-11-15 | 2026-12-23 | omarchy-mac: give Apple Silicon power profiles the CPU frequency floor |
| [omacom/omarchy-mac-pkgs#133](https://github.com/omacom/omarchy-mac-pkgs/pull/133) | 2026-11-12 | 2026-12-06 | Wait only for the replayed input events before the passphrase prompt |
| [omacom/omarchy-mac-pkgs#132](https://github.com/omacom/omarchy-mac-pkgs/pull/132) | 2026-11-12 | 2026-12-02 | omarchy-mac-boot: dtb-overlays: read the device tree to the end |
| [omacom/omarchy-mac-pkgs#131](https://github.com/omacom/omarchy-mac-pkgs/pull/131) | 2026-11-12 | 2026-12-01 | omarchy-mac: start fprintd after the Touch ID activation, once a node |
| [omacom/omarchy-pkgs#5160](https://github.com/omacom/omarchy-pkgs/pull/5160) | 2026-12-08 | 2026-12-20 | btop 1.4.8-1.3: add M4 SoC die temperature fallbacks (apple_pmp, CPU Die Hottest) |
| [omacom/omarchy-pkgs#3281](https://github.com/omacom/omarchy-pkgs/pull/3281) | 2026-11-22 | 2026-11-28 | speakersafetyd 3.0.0-1: drop the J504 patch, now upstream |
| [omacom/omarchy-pkgs#3141](https://github.com/omacom/omarchy-pkgs/pull/3141) | 2026-11-20 | 2026-12-16 | aurora-fwextract: keep M4-family Wi-Fi firmware, camera tuning, and camera ANE networks |
| [omacom/omarchy-mac-installer#212](https://github.com/omacom/omarchy-mac-installer/pull/212) | 2026-11-10 | 2026-11-22 | Collect M4-family Wi-Fi from the installed macOS (port of aurora-installer 34f90a5) |
| [joshuaswarren/omarchy-mlx#1448](https://github.com/joshuaswarren/omarchy-mlx/pull/1448) | 2026-12-01 | 2026-12-01 | omarchy: enable coalesced GDN, greedy-word, online-rope SDPA, and fast Q4 decode defaults on Apple M4 (G16G) |
| [joshuaswarren/omarchy-mlx#890](https://github.com/joshuaswarren/omarchy-mlx/pull/890) | 2026-11-25 | 2026-11-27 | omarchy: add a G16G (M4) batch work row: 60000 |
| [chadmed/triforce#12](https://github.com/chadmed/triforce/pull/12) | 2026-11-14 | 2026-11-15 | Fix the steering vector phase |

## Open upstream (69: 63 ready, 6 draft)

| Pull Request | Status | Opened | Updated | Title |
| --- | --- | --- | --- | --- |
| [aurora-silicon/linux#8438](https://github.com/aurora-silicon/linux/pull/8438) | ready | 2026-12-25 | 2026-12-25 | drm/apple: iomfb_m4: power off internal panel cleanly on shutdown |
| [aurora-silicon/linux#8437](https://github.com/aurora-silicon/linux/pull/8437) | ready | 2026-12-25 | 2026-12-25 | irqchip/apple-aic: route T8132 device IRQs to the E-cluster |
| [aurora-silicon/linux#8436](https://github.com/aurora-silicon/linux/pull/8436) | ready | 2026-12-25 | 2026-12-25 | media: apple: ave: allow 8K HEVC encode on T8132 and clamp H.264 framesizes to 4096 |
| [aurora-silicon/linux#8435](https://github.com/aurora-silicon/linux/pull/8435) | ready | 2026-12-25 | 2026-12-25 | drm/apple: iomfb_m4: preserve swap timing deadline on idle-cache swaps |
| [aurora-silicon/linux#8431](https://github.com/aurora-silicon/linux/pull/8431) | ready | 2026-12-25 | 2026-12-25 | arm64: dts: apple: t8132-j604: declare apple,sleep-ssps on USB-PD controllers |
| [aurora-silicon/linux#7820](https://github.com/aurora-silicon/linux/pull/7820) | ready | 2026-12-23 | 2026-12-24 | drm/apple: iomfb_m4: re-present backlight on lid open |
| [aurora-silicon/linux#7815](https://github.com/aurora-silicon/linux/pull/7815) | ready | 2026-12-23 | 2026-12-24 | arm64: dts: apple: t8132-j604: declare supports-clkreq on port00 |
| [aurora-silicon/linux#7814](https://github.com/aurora-silicon/linux/pull/7814) | ready | 2026-12-23 | 2026-12-25 | arm64: dts: apple: t8132-j604: enable USB 3.2 Gen 2 (10 Gb/s) on Type-C ports |
| [aurora-silicon/linux#7813](https://github.com/aurora-silicon/linux/pull/7813) | ready | 2026-12-23 | 2026-12-25 | media: apple: isp: keep T8132 firmware idling for 5 s between streams |
| [aurora-silicon/linux#7812](https://github.com/aurora-silicon/linux/pull/7812) | ready | 2026-12-23 | 2026-12-24 | ASoC: tas2764: mask TDM clock fault IRQ on shutdown-dance amplifiers |
| [aurora-silicon/linux#7810](https://github.com/aurora-silicon/linux/pull/7810) | ready | 2026-12-23 | 2026-12-24 | ASoC: apple: macaudio: grant J604 tweeter HPF restoration |
| [aurora-silicon/linux#7807](https://github.com/aurora-silicon/linux/pull/7807) | ready | 2026-12-23 | 2026-12-25 | Bluetooth: hci_bcm4377: advertise wideband speech on the BCM4388 |
| [aurora-silicon/linux#4063](https://github.com/aurora-silicon/linux/pull/4063) | ready | 2026-12-03 | 2026-12-24 | sched/fair: raise misfit rotation interval to 16x base slice |
| [aurora-silicon/linux#2696](https://github.com/aurora-silicon/linux/pull/2696) | draft | 2026-11-21 | 2026-12-25 | media: apple: avd: Program the T8132 AXI2AF bridge at power-up |
| [aurora-silicon/linux#2020](https://github.com/aurora-silicon/linux/pull/2020) | draft | 2026-11-15 | 2026-12-25 | sched/fair: Treat a task that runs without sleeping on a smaller CPU as misfit |
| [aurora-silicon/linux#1998](https://github.com/aurora-silicon/linux/pull/1998) | ready | 2026-11-15 | 2026-12-25 | PCI: apple: power the J604's empty SD card reader down, as macOS does |
| [aurora-silicon/linux#1995](https://github.com/aurora-silicon/linux/pull/1995) | draft | 2026-11-15 | 2026-12-25 | media: apple: avd: decode 10-bit HEVC into P030 (new V4L2 format) |
| [aurora-silicon/aura#1036](https://github.com/aurora-silicon/aura/pull/1036) | ready | 2026-12-23 | 2026-12-23 | kboot: export T8132 ATC CIO calibration from the ADT |
| [aurora-silicon/aura#1035](https://github.com/aurora-silicon/aura/pull/1035) | ready | 2026-12-23 | 2026-12-25 | pcie_fdt: publish every APCIe root port's own tables, not only port 0's |
| [aurora-silicon/aura#266](https://github.com/aurora-silicon/aura/pull/266) | draft | 2026-11-15 | 2026-12-25 | nvme: start a post-M4 ANS from off once, restart soon when the NVMe session needs a reboot |
| [omacom/omarchy-mac-pkgs#383](https://github.com/omacom/omarchy-mac-pkgs/pull/383) | ready | 2026-12-25 | 2026-12-25 | omarchy-mac-boot: build stock m1n1 stage 2 with the running Mac's own device tree |
| [omacom/omarchy-mac-pkgs#307](https://github.com/omacom/omarchy-mac-pkgs/pull/307) | ready | 2026-12-11 | 2026-12-25 | omarchy-mac: map ALT to OPT in platform key-names |
| [omacom/omarchy-mac-pkgs#259](https://github.com/omacom/omarchy-mac-pkgs/pull/259) | ready | 2026-12-04 | 2026-12-25 | omarchy-mac: add hardware True Tone daemon using DCP panel_adaptation |
| [omacom/omarchy-mac-pkgs#251](https://github.com/omacom/omarchy-mac-pkgs/pull/251) | ready | 2026-12-03 | 2026-12-25 | omarchy-mac: tune Apple ANS2 Btrfs async discard and boot-time fstrim |
| [omacom/omarchy-mac-pkgs#246](https://github.com/omacom/omarchy-mac-pkgs/pull/246) | ready | 2026-12-03 | 2026-12-25 | omarchy-mac-boot, omarchy-mac: persist LUKS2 allow-discards and enable fstrim.timer |
| [omacom/omarchy-mac-pkgs#245](https://github.com/omacom/omarchy-mac-pkgs/pull/245) | ready | 2026-12-03 | 2026-12-25 | omarchy-mac: set Apple ISP camera mains frequency from system timezone |
| [omacom/omarchy-mac-pkgs#239](https://github.com/omacom/omarchy-mac-pkgs/pull/239) | ready | 2026-12-02 | 2026-12-25 | omarchy-mac: avoid steady-state loginctl and MainPID forks in audio watchdog |
| [omacom/omarchy-mac-pkgs#230](https://github.com/omacom/omarchy-mac-pkgs/pull/230) | ready | 2026-12-01 | 2026-12-25 | omarchy-mac: normalize hidden Asahi DSP mic source to unity |
| [omacom/omarchy-mac-pkgs#142](https://github.com/omacom/omarchy-mac-pkgs/pull/142) | ready | 2026-11-14 | 2026-12-25 | Follow the room light with the keyboard backlight |
| [omacom/omarchy-mac-pkgs#134](https://github.com/omacom/omarchy-mac-pkgs/pull/134) | draft | 2026-11-12 | 2026-12-23 | Name the 14-inch MacBook Pro M4 panel: 10-bit, Display P3 |
| [omacom/omarchy-pkgs#6731](https://github.com/omacom/omarchy-pkgs/pull/6731) | ready | 2026-12-25 | 2026-12-25 | hyprland 0.57.2-29: only pick FP16 work buffers in auto for HDR, linear, or ICC output |
| [omacom/omarchy-pkgs#6445](https://github.com/omacom/omarchy-pkgs/pull/6445) | ready | 2026-12-23 | 2026-12-25 | avd-fw 0.2.aurora5-1: bump to 23240ad0 (T8132/M4 SRAM +0x94000 fix) |
| [omacom/omarchy-pkgs#5913](https://github.com/omacom/omarchy-pkgs/pull/5913) | ready | 2026-12-17 | 2026-12-25 | wf-recorder 0.6.0-3.1: fix washed-out FFmpeg 9 screen recordings on aarch64 |
| [omacom/omarchy-pkgs#5273](https://github.com/omacom/omarchy-pkgs/pull/5273) | ready | 2026-12-09 | 2026-12-25 | aquamarine 0.16.0-2.4: expose PQ_REFERENCE_LUMINANCE and skip modeset on EDR HDR updates |
| [omacom/omarchy-pkgs#5272](https://github.com/omacom/omarchy-pkgs/pull/5272) | ready | 2026-12-09 | 2026-12-25 | hyprland 0.57.2-29: use PQ_REFERENCE_LUMINANCE and dynamic visible-scene HDR MaxCLL |
| [omacom/omarchy-pkgs#4931](https://github.com/omacom/omarchy-pkgs/pull/4931) | ready | 2026-12-06 | 2026-12-25 | triforce-lv2: backport upstream steering vector phase fix (0.3.2-3) |
| [omacom/omarchy-pkgs#3340](https://github.com/omacom/omarchy-pkgs/pull/3340) | ready | 2026-11-23 | 2026-12-25 | hyprland 0.57.2-29: allocate the blur stencil as a stencil-only texture |
| [omacom/omarchy-pkgs#3259](https://github.com/omacom/omarchy-pkgs/pull/3259) | ready | 2026-11-22 | 2026-12-25 | hyprland 0.57.2-29: render the groupbar gradient textures one pixel wide |
| [omacom/omarchy-pkgs#3180](https://github.com/omacom/omarchy-pkgs/pull/3180) | ready | 2026-11-21 | 2026-12-25 | hyprland 0.57.2-29: keep wl-output-global-grace.patch from crashing the unit tests |
| [omacom/omarchy-pkgs#2758](https://github.com/omacom/omarchy-pkgs/pull/2758) | ready | 2026-11-14 | 2026-12-25 | omarchy-power-profiles-daemon: Apple Silicon CPU profiles as macOS runs them |
| [omacom/omarchy#24220](https://github.com/omacom/omarchy/pull/24220) | ready | 2026-12-23 | 2026-12-25 | Enable battery-only Wi-Fi power save on Apple Silicon BCM4388 (14e4:4434) |
| [omacom/omarchy#23143](https://github.com/omacom/omarchy/pull/23143) | ready | 2026-12-14 | 2026-12-25 | Tint monochrome tray icons and follow barForeground on light bars |
| [omacom/omarchy#23132](https://github.com/omacom/omarchy/pull/23132) | ready | 2026-12-14 | 2026-12-17 | Preserve ScreenSaver inhibits across omarchy-shell restarts |
| [omacom/omarchy#22891](https://github.com/omacom/omarchy/pull/22891) | ready | 2026-12-11 | 2026-12-22 | Rename modifier names from platform key-names in the keybindings menu |
| [omacom/omarchy#22565](https://github.com/omacom/omarchy/pull/22565) | ready | 2026-12-09 | 2026-12-09 | Wait for the tray host before prewarming the browser |
| [omacom/omarchy#22555](https://github.com/omacom/omarchy/pull/22555) | ready | 2026-12-09 | 2026-12-09 | Keep four-finger window moves inside each monitor's workspace block |
| [omacom/omarchy#19590](https://github.com/omacom/omarchy/pull/19590) | ready | 2026-11-20 | 2026-12-23 | Let the balanced CPU floor follow the smallest core |
| [omacom/omarchy#18583](https://github.com/omacom/omarchy/pull/18583) | ready | 2026-11-12 | 2026-12-06 | Keep the keyboard backlight's restore level across a reboot |
| [omacom/omarchy#18582](https://github.com/omacom/omarchy/pull/18582) | ready | 2026-11-12 | 2026-12-23 | Give a built-in panel the monitor settings its platform package names |
| [omacom/omarchy#18177](https://github.com/omacom/omarchy/pull/18177) | ready | 2026-11-08 | 2026-12-06 | Let a platform leave keys its keyboards lack out of the keybindings menu |
| [omacom/libva-v4l2_request#133](https://github.com/omacom/libva-v4l2_request/pull/133) | ready | 2026-12-25 | 2026-12-25 | decode: release locks while vaSyncSurface and vaExportSurfaceHandle wait for CAPTURE |
| [omacom/libva-v4l2_request#132](https://github.com/omacom/libva-v4l2_request/pull/132) | ready | 2026-12-25 | 2026-12-25 | av1: submit each frame at EndPicture on the AVD |
| [omacom/libva-v4l2_request#130](https://github.com/omacom/libva-v4l2_request/pull/130) | ready | 2026-12-23 | 2026-12-23 | context: keep up to 16 bitstream buffers in flight |
| [omacom/libva-v4l2_request#129](https://github.com/omacom/libva-v4l2_request/pull/129) | ready | 2026-12-23 | 2026-12-23 | avd: take the VP9 maximum frame size from the kernel |
| [omacom/libva-v4l2_request#128](https://github.com/omacom/libva-v4l2_request/pull/128) | ready | 2026-12-23 | 2026-12-23 | surface: size exported 10-bit backings for AV1 and VP9 too |
| [omacom/libva-v4l2_request#124](https://github.com/omacom/libva-v4l2_request/pull/124) | ready | 2026-11-22 | 2026-12-06 | tests: do not read the interrupt fixture's pid file half written |
| [omacom/libva-v4l2_request#123](https://github.com/omacom/libva-v4l2_request/pull/123) | ready | 2026-11-22 | 2026-12-06 | tests: let resource-campaign accept heap growth the allocator accounts for |
| [omacom/libva-v4l2_request#122](https://github.com/omacom/libva-v4l2_request/pull/122) | ready | 2026-11-22 | 2026-12-06 | ci: lower vm.mmap_rnd_bits for the 20.04 sanitizer job |
| [omacom/libva-v4l2_request#121](https://github.com/omacom/libva-v4l2_request/pull/121) | ready | 2026-11-22 | 2026-12-06 | ci: strip the project prefix from meson test --list |
| [omacom/libva-v4l2_request#120](https://github.com/omacom/libva-v4l2_request/pull/120) | ready | 2026-11-22 | 2026-12-06 | ci: give cppcheck libva's va_version.h |
| [omacom/libva-v4l2_request#118](https://github.com/omacom/libva-v4l2_request/pull/118) | ready | 2026-11-22 | 2026-12-06 | context: when every rebind spare is busy, wait for the first to free |
| [omacom/libva-v4l2_request#117](https://github.com/omacom/libva-v4l2_request/pull/117) | ready | 2026-11-22 | 2026-12-23 | context: decode into an idle CAPTURE buffer instead of waiting on a busy surface |
| [omacom/libva-v4l2_request#116](https://github.com/omacom/libva-v4l2_request/pull/116) | ready | 2026-11-21 | 2026-12-06 | ci: pin the x86_64 jobs to ubuntu-24.04 |
| [omacom/libva-v4l2_request#115](https://github.com/omacom/libva-v4l2_request/pull/115) | draft | 2026-11-16 | 2026-12-06 | encode: H.264/HEVC on V4L2 stateful encoders, packed sequence header for H.264 only |
| [omacom/folio#582](https://github.com/omacom/folio/pull/582) | ready | 2026-12-17 | 2026-12-17 | Start columns at the folder opened by a plugin sidebar item |
| [ammen99/wf-recorder#366](https://github.com/ammen99/wf-recorder/pull/366) | ready | 2026-12-16 | 2026-12-25 | frame-writer: negotiate BT.709 colorspace and color range with libavfilter |
| [basecamp/omarchy-basecamp-plugin#33](https://github.com/basecamp/omarchy-basecamp-plugin/pull/33) | ready | 2026-12-14 | 2026-12-14 | Fix monochrome icon contrast on light themes and transparent bars |
| [basecamp/omarchy-basecamp-plugin#32](https://github.com/basecamp/omarchy-basecamp-plugin/pull/32) | ready | 2026-12-12 | 2026-12-14 | Add setting to open notifications in Basecamp app or browser |
| [basecamp/omarchy-hey-plugin#33](https://github.com/basecamp/omarchy-hey-plugin/pull/33) | ready | 2026-12-14 | 2026-12-14 | Fix monochrome icon contrast on light themes and transparent bars |
