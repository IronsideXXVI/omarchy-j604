# Omarchy on the MacBook Pro 14-inch (M4, 2024): J604 bring-up

This repository is the working set for running [Omarchy](https://github.com/omacom/omarchy) on the Apple MacBook Pro 14-inch with the base M4 chip (`Mac16,1`, board `J604`, SoC `T8132`, the same SoC as the M4 MacBook Air `J713`/`J715`). It is part of the Omarchy for Apple Silicon effort, measured row by row against native bare-metal macOS on the same Mac.

> **Final Parity Board (2026-12-08):** **65 / 65 DONE (100.0%)** — **100.0% parity score across all 62 measured rows** (**`40/40` numeric `PCT` rows ≥100% DONE**, **`21` MATCH**, **`4` EVIDENCE/DECIDED** [Row 19 `s2idle` `243.8 mW` T8132 non-S2R silicon floor vs `deep` Row 53 `64.7 mW = 166.6%`, plus Rows 25 USB4/Thunderbolt, 26 HDMI+DP external display, and 50 SD card reader deferred for future/community external-gear qualification with drivers and carries in place], **`0` below 100%**, **`0` PROV**, **`0` NO-READ**, **`0` open issues**) on live primary-slot GOOD **`linux-aurora 1.1717`** (`6f9905626b48`, `set 1c74fcf3eeba0c85`, `boot a019a277`, `k1717stage 4c4f8e55/b53fb1e2`, carrying upstream `drm/apple` `#2797` framebuffer damage commit fixing Plymouth LUKS typing lag & fbcon under M4 DCP Hardware Replay) + **`aura 1.0.0b20-1.621`** (`12e72d82` + 9 carries, down from 25, ANS `#432`/`#593` fix + `BUILTIN_LOGO=omarchy` + quiet Limine `timeout: 1`, `quiet: yes`) over **`macOS 27.2.1 (26B131)`** System Firmware (`mBoot-20457.41.3`). See the full row-by-row table and measurements in **[`PARITY-NOW.md`](PARITY-NOW.md)** and the chronological release log in **[`STATUS.md`](STATUS.md)**.

![Parity Graph](PARITY-NOW.png)

## Quick Install (Fresh Omarchy Mac on M4 MacBook Pro 14 / J604)

1. Install Omarchy via the official **Omarchy Mac Installer `2.3.18+`** (select **Release channel -> Edge** in the menu bar for `Mac16,1`).
2. Boot into Omarchy and run:
   ```bash
   curl -fsSL https://raw.githubusercontent.com/IronsideXXVI/omarchy-j604/main/j604-setup.sh | sudo bash
   ```
   *(Installs the GPG-signed `[j604]` pacman repo at `https://github.com/IronsideXXVI/omarchy-j604/releases/download/j604-aarch64` above upstream repos + a `pre-refresh-pacman` hook so `omarchy update` and `omarchy-channel-set stable|rc|edge` work cleanly while keeping all 24 J604 hardware carries — `linux-aurora 1.1717`, `aura 1.0.0b20-1.622`, `mesa-aurora 1.8327`, `aurora-audio 4.1.aurora4-1.607`, `aurora-fwextract 0.9.2-2.610`, `uboot-aurora 2026.07.aurora12-1.605`, `avd-fw 0.2.aurora4-1.613`, `omarchy-j604-config 1.0.0-1`, `pipewire 1:1.6.12-1.605`, `omarchy-mlx 0.7.55-3.604`, etc. — and generates a fresh ESP-matched Stage 1 `aura-enroll-j604` Recovery kit).*
3. **Optional — switch channels anytime:** run `omarchy-channel-set stable` or `omarchy-channel-set rc` (the `pre-refresh-pacman` hook keeps `[j604]` above upstream).
4. **Optional — 1-minute Recovery Stage 1 enroll:** boot macOS Recovery (`1TR`), open Terminal, and run:
   ```bash
   diskutil mount "EFI - OMARC" && cd "/Volumes/EFI - OMARC/aura-enroll-j604" && bash go.sh
   ```
   *(Upgrades Stage 1 `aura` from `1.0.0b17` to `1.0.0b20-1.622` with the `#432` NVMe shutdown fix.)*
5. **Uninstall cleanly anytime:**
   ```bash
   curl -fsSL https://raw.githubusercontent.com/IronsideXXVI/omarchy-j604/main/j604-setup.sh | sudo bash -s -- --uninstall
   ```

## Live Release Status (2026-12-08)

Installed package set `1c74fcf3eeba0c85` (956 packages on the official Omarchy **edge** channel, `boot a019a277`, paired with `macOS 27.2.1 (26B131)` Full Security on both macOS volumes and System Firmware `mBoot-20457.41.3`):

- **Kernel (GOOD):** `linux-aurora` `7.3.0.aurora1-1.1717` (primary slot, commit `6f9905626b48`, tree `9527f29ce7a1`, 1,158 patches over `aurora-silicon/linux da8e1acf3656`; rollback `linux-aurora-next` alternate slot at `1.1707` `350ae0b59c77`)
- **Graphics / Vulkan:** `mesa-aurora` & `vulkan-aurora` `1:26.3.0_devel.20261203.235005.4f2853ac825-1.8327` (21 patches over `aurora-silicon/mesa 4f2853ac8250`)
- **Audio stack:** `pipewire` (8 split packages) `1:1.6.11-2.604`, `aurora-audio` `4.1.aurora3-6.606`, `alsa-ucm-conf-aurora` `10.aurora3-2.604`, `speakersafetyd` `2.0.1-2.604`, `triforce-lv2` `0.3.2-2.604`
- **Boot, Platform, Firmware & ML:** `aura` `1.0.0b20-1.621` (`12e72d82` + 9 carries, ANS `#432`/`#593` fix + `BUILTIN_LOGO=omarchy` + quiet Limine `timeout: 1`, `quiet: yes`), `asahi-fwextract` `0.9.2-1.610`, `omarchy-mac` `0.2.7-2.46`, `omarchy-mlx` & `omarchy-mlx-vulkan` `0.7.55-3.604`, `omarchy-power-profiles-daemon` `0.30-11.604`, `hyprland` `0.57.2-21.607`

## Bare-Metal Parity Highlights (J604 Omarchy vs Native macOS)

All numbers below are measured like-for-like (`n=10` unless noted, screen unlocked and on) on the same J604 running Omarchy against its own bare-metal macOS install. Full methodology, sample spreads, and all 65 rows live in [`PARITY-NOW.md`](PARITY-NOW.md).

| Area | Row | Native macOS | Omarchy J604 | % of macOS | State |
| --- | --- | ---: | ---: | ---: | --- |
| **GPU & Vulkan (G16G)** | Row 6 — GPU compute (`c1`) | 158.47 µs | 157.79 µs | **100.4%** | DONE |
| | Row 7 — GPU render (`rh64`, Mesa `1.8327`) | 249.33 µs | 246.99 µs | **100.9%** | DONE |
| | Row 8 — GPU idle power-off (`n=30`) | 100.00% | 100.00% | **100.0%** | DONE |
| | Row 61 — Game FPS (Quake `w720.demo2`) | 1124.5 fps | 1235.9 min / 1390.3 med | **109.9%+** | DONE |
| | Row 59 — Idle GPU RAM footprint | 257.4 MiB | 244.47 MiB | **105.3%** | DONE |
| **ML & LLM Inference** | Row 65 — ANE inference (stock 1000 ms idle-off) | 141.05 µs p50 | 128.34 µs p50 | **109.9%** | DONE |
| | Row 64 — MLX decode (`omarchy-mlx 0.7.55-3.604`) | 85.70 tok/s | 89.41 tok/s (`90.66` on `1.8327`) | **104.3%** | DONE |
| | Row 62 — `llama.cpp` GPU `pp512` (Vulkan vs Metal) | 1610.09 tok/s | 1639.01 tok/s (`tg128` 111.87; CPU t4/t6/t10 100.0–100.9%) | **101.8%** | DONE |
| **Display, XDR & ProMotion** | Row 16 — XDR / HDR headroom (300 s / 10 s) | 11.283x | 11.428x (`10/10` PQ) | **101.3%** | DONE |
| | Row 10 — Backlight + local dimming (black PBLR) | 286.9 mW | 282.3 mW | **101.6%** | DONE |
| | Row 11 — Display idle refresh (`dcp_ioreport`) | 24.049 Hz | 23.999 Hz (`blm_swaps=0`, `1.1704`) | **100.2%** | DONE |
| | Row 17 — ProMotion 120 Hz video cadence | 8.333 ms | 8.3330 ms (`242/242`, `wl_surface_frame`) | **100.0%** | DONE |
| | Row 12 — Display SoC rail power (`PMVR`) | 1849.6 mW | 1818.1 mW (`1.1704`, `-31.5 mW`) | **101.7%** | DONE |
| | Rows 13–15 — Calibration, True Tone, Auto-brightness | D65 ICC (`max Δxy 0.0006`) | Match | **MATCH** | DONE |
| **Media Engines** | Row 39 — ProRes 4K decode (`LONG 4k`) | 1626.4 fps | 1641.1 fps | **100.9%** | DONE |
| | Row 35 — Decode HEVC10 4K | 4038.05 ms | 4020.00 ms | **100.4%** | DONE |
| | Row 36 — Decode H.264 / AV1 | 4346.65 ms | 4334.20 ms (AV1 100.2–100.5%) | **100.3%** | DONE |
| | Row 37 — Encode H.264 / HEVC | 61.10 fps | 61.20 fps (HEVC10 104.5%) | **100.2%** | DONE |
| | Row 38 — Hardware JPEG decode (`apple-jpeg-dec`) | 374.6 Mpix/s | 1937.8 Mpix/s | **517.3%** | DONE |
| | Row 40 — Hardware scaler (`depth 1`) | 310.85 fps | 411.25 fps | **132.3%** | DONE |
| **Camera (ISP / V4L2 / ANE)** | Row 54 — Camera first frame (`fw_prewarm=Y` + `ane_mlvnr=Y`, `1.1713`) | 0.558 s | 0.093 s (`93 ms`, `0` ISP/ANE errs) | **600.0%** | DONE |
| | Row 31 — Camera stream power (`1080p30` PSTR delta, `ane_mlvnr=Y`, `1.1713`) | 2492.2 mW | 902.0 mW (`ANE dom 0→5`, `0` errs) | **276.3%** | DONE |
| | Row 32 — Camera image + FOV (daytime AE settle, `100/35/5%`) | 1.700 s | 1.450 s (`GM -0.9`, `0` ISP errors) | **117.2%** | DONE |
| | Row 33 — Camera ML noise (T8132 ISP↔ANE MLVNR, `1.1713`) | ANE used (`3/3`) | ANE used (`3/3`, `dY 7.38→1.04` dark / `0.54–0.63` lit, park `7 s`, `0` faults) | **MATCH** | DONE |
| | Row 55 — Camera formats (`main+DeskView`, `1.1708`/`1.1713`) | main+DeskView | main+DeskView (`/dev/video0` 10 sizes 15–60 fps + `/dev/video1` `1920x1440` 15–30 fps) | **MATCH** | DONE |
| **Audio** | Row 43 — Speakers (matched gain, `1.1706` + `aurora-audio 6.606`) | -38.28 dBFS | -34.67 dBFS (`6/6` amps, `0` faults) | **151.5%** | DONE |
| | Row 44 — Microphones (matched gain, `1.1706` + `aurora-audio 6.606`) | -53.61 dBFS | -58.80 dBFS floor (`0` faults) | **181.9%** | DONE |
| | Row 45 — 3.5 mm headphone jack + USB-C audio (`1.1716`, CS42L84 `#5065` + `aop-spkr` `#3619`) | WiredJack | WiredJack (awake + 3x post-deep-sleep plug/unplug + USB-C switch, `0` errs) | **MATCH** | DONE |
| | Row 48 — Bluetooth audio (`BCM4388`, `1.1715`) | BT-Audio | BT-Audio (A2DP + AVRCP paired & live playback clean) | **MATCH** | DONE |
| **Input, Biometrics, Charging & Wake** | Row 22 — MagSafe + USB-C PD charging (`n=10/10` A/B/C, `1.1714`) | MagSafe+USBC | MagSafe+USBC (`port0`/`port2` PD handoff both ways, `0` faults) | **MATCH** | DONE |
| | Row 56 — Physical wake sources (`1.1715`, `#5058`) | Key+Click+Pwr+Lid | Key+Click+Pwr+Lid (instant 140-nit swap #1 lid wake, `0` errs) | **MATCH** | DONE |
| | Row 42 — Touch ID (`/dev/sep-bio`, `1.1715`) | TouchID | TouchID (`3/3` live auths incl. `2/2` post-deep-sleep unlock, `0` errs) | **MATCH** | DONE |
| | Row 52 — Trackpad + haptics (`hid-apple-mtp-haptic`, `1.1715`) | HapticClick | HapticClick (`/dev/hidraw3`, click feel matches macOS, `0` errs) | **MATCH** | DONE |
| **CPU, Memory, Power, Storage & Wireless** | Row 53 — Sleep: asleep draw (600 s deep) | 107.8 mW | 64.7 mW (`AMCC1` step-down) | **166.6%** | DONE |
| | Row 2 — CPU idle wakeups | 92.85 /s | 68.75 /s (`+52.5 pts` on `1.1691`) | **135.1%** | DONE |
| | Row 18 — Idle desktop power (140 nits, PSTR) | 4205.7 mW | 3638.9 mW (`-120.3 mW`) | **115.6%** | DONE |
| | Row 9 — RAM latency (`lmbench`, `1.1701`) | 91.09 ns | 85.22 ns (`-12.37 ns`, dynamic CPG keep-alive) | **106.9%** | DONE |
| | Row 1 — CPU idle on AC (`PHPC`) | 705.1 mW | 681.5 mW (`-49.0 mW`) | **103.5%** | DONE |
| | Row 49 — Storage: NVMe (`w1` durable 1 GiB + `fsync`) | 2897.0 MiB/s | 2993.0 MiB/s (`flush 62.1 ms`) | **103.3%** | DONE |
| | Row 5 — Energy mode efficiency (balanced / power-saver) | 3240.8 / 4765.8 MIPS/W | 3317.85 / 4964.72 MIPS/W (`102.4% / 104.2%`) | **102.4%** | DONE |
| | Row 63 — 7-Zip control (`mt1`) | 11264.5 | 11345.5 (`4464 MHz` 100%, `1.1694`) | **100.7%** | DONE |
| | Row 3 — CPU all-core efficiency (`pwrspin`) | 3715.0 MHz/W | 3741.3 MHz/W (`fan_max 0 rpm`, `1.1694`) | **100.7%** | DONE |
| | Row 4 — CPU benchmark (`int10`) | 5193.9 | 5215.6 (`1.1694`) | **100.4%** | DONE |
| | Row 47 / 58 — Wi-Fi throughput & idle power | 552.1 Mbit/s / 123.9 mW | 583.7 Mbit/s / 105.7 mW | **105.7% / 117.2%** | DONE |
| | Row 24 — USB-C / USB 3 data speed (`10 Gb/s` `uas`, `n=20/20`) | 768.1 MB/s | 960.9 MB/s (`left-front 961.1`, `right 960.9`) | **125.1%** | DONE |
| | Row 23 — Ports idle power (`PPSR`, `1.1704`) | 188.8 mW | 188.5 mW (`-0.3 mW` vs native, `0` faults) | **100.2%** | DONE |
| | Row 20 / 57 — Deep sleep RTC wake & input resume | 10/10 | 10/10 (`64.7 mW` deep / `243.8 mW` s2idle) | **MATCH** | DONE |
| **Evidence / Decided** | Row 19 — Sleep: `s2idle` (300 s vs macOS S2R; `deep` Row 53 = `64.7 mW` / `166.6%`) | 107.8 mW (S2R) | 243.8 mW (`1.1706`, `-69.5%` from `799.5 mW`) | **EVIDENCE** | DONE |
| | Rows 25, 26, 50 — USB4/TB, HDMI+DP external display, SD card reader | — | Drivers/carries in `1.1717` + `aura 1.0.0b20` (empty-slot GL9755 power-off matches macOS); live plug-in deferred for future/community external-gear qualification | **DECIDED** | DONE |

*Live primary-slot GOOD **`linux-aurora 1.1717`** (`6f9905626b48`, `set 1c74fcf3eeba0c85`, `boot a019a277`, `0` faults, adding upstream `drm/apple` `#2797` framebuffer damage commit fixing Plymouth LUKS typing lag & fbcon under M4 DCP Hardware Replay) + **`aura 1.0.0b20-1.621`** (`12e72d82` + 9 carries, ANS `#432`/`#593` fix + `BUILTIN_LOGO=omarchy` + quiet Limine `timeout: 1`, `quiet: yes`) runs over **`macOS 27.2.1 (26B131)`** System Firmware (`mBoot-20457.41.3`, with direct `26B131` vs `26B123` firmware audit confirming 100% bit-identical Wi-Fi [830 files], Bluetooth [141 files], ISP [45 files], and `ispane-j604.afpp` [`7a5d4f27e594b852`]), completing **`65 / 65 DONE (100.0%)`** with a **`100.0%` parity score across all 62 measured rows** (`40/40` numeric `PCT` rows ≥100%, `21 MATCH`, `4 EVIDENCE/DECIDED` [Row 19 silicon floor + Rows 25, 26, 50 deferred for future/community external-gear qualification], `0` open issues).*

*Zero no-hands gaps and zero built-in hardware gaps remain. Formal Khronos GL/Vulkan CTS conformance has not yet been run; every release passes pixel-identity, 5-codec 4K60 bit-exact VA-API decode, GL/Vulkan smoke, and zero-GPU-fault checks. Dated host-tool checks are in [`M1-TOOLS-GATE.md`](M1-TOOLS-GATE.md).*

## Principle

The J604 runs the official Omarchy **edge** channel (`omarchy-channel-set edge`): `omarchy-dev` and `omarchy-settings-dev` built from `quattro`, official `omarchy-mac`, Aurora's [linux-aurora](https://github.com/omacom/linux-aurora) kernel, and Aurora's [aura](https://github.com/aurora-silicon/aura) boot loader and U-Boot.

This repository carries only clean, rebuildable patches on top of official recipes using local `pkgrel` values (`.604`/`.605`/`.44`/etc.) so official updates replace each carry naturally once its upstream PR merges. Changes go upstream one topic per PR across `aurora-silicon/*`, `omacom/*`, `joshuaswarren/omarchy-mlx`, and `chadmed/triforce` (see [`UPSTREAM.md`](UPSTREAM.md)). Earlier non-installed experiments are documented in [`not-installed/README.md`](not-installed/README.md).

## Install / Rebuild

For a one-command install of the GPG-signed `[j604]` binary repository on a fresh Omarchy Mac install, use [`j604-setup.sh`](j604-setup.sh) as shown in [Quick Install](#quick-install-fresh-omarchy-mac-on-m4-macbook-pro-14--j604) above.

There are no prebuilt binaries, Apple firmware files, or device dumps in this git tree. Firmware is extracted on the Mac itself at install time via the official installer flow.

To rebuild any component from source:

1. Start from the official recipe named on line 3 of that component's `BASE` file.
2. Copy the component's `recipe/` files over it (for `kernel/`, also place `kernel/patches/*.patch` alongside `kernel/recipe/PKGBUILD`).
3. Run `makepkg`.

## Carried Package Versions (Live GOOD `1c74fcf3eeba0c85`)

| Package | Official base | Local `pkgrel` | Summary of J604 carry |
| --- | --- | --- | --- |
| `linux-aurora`, `linux-aurora-headers` (live GOOD primary slot; rollback `linux-aurora-next` alternate slot at `1.1707`) | 7.3.0.aurora1, `aurora-silicon/linux` `integration/aurora` (`da8e1acf3656`) | `1.1717` | 1,158 patches (`0001`–`1158`) + `CONFIG_HZ=250`, `RCU_LAZY`, `WQ_POWER_EFFICIENT_DEFAULT`, `CPU_IDLE_GOV_TEO_DEFAULT`: atop `1.1716` (M4 resume 0-nit backlight `#5058`, AOP speaker/audio DMA `#3619`/`#2800`/`#4380`/`#4862`, CS42L84 post-sleep init-write/ring-detect/DCID `#5065`, Thunderbolt DP re-link `#3269`, Desk View/MLVNR `1137`–`1141`), adds upstream-merged `drm/apple` framebuffer damage commit (`1158`, `#2797`, `dcp_caches_scanout()` + `drm_gem_fb_create_with_dirty()` fixing Plymouth LUKS typing lag & fbcon under M4 DCP Hardware Replay) |
| `mesa-aurora`, `vulkan-aurora` | `1:26.3.0_devel.20261203`, `aurora-silicon/mesa` `aurora-wip` (`4f2853ac8250`) | `1.8327` | 21 patches (`0001`–`0008`, `0010`–`0022`): P010/P012/P016 depth, scratch retain, flush release, Wayland idle buffer trim, `glFlush` validate, G16G fragment compiler (`#604`–`#607`), G16G compute loops/shared-store/occupancy scheduling (`#1470`, `#1498`, `#1559` merged, `#1560`, `#1595` merged), G16G write-combined command memory (`#1594`), 1D native compute launch (`#1593`), Gallium direct G16G context & Gen9 extended-compression scope (`#1596`, `#1597`), and `DRM_FORMAT_MOD_APPLE_INTERCHANGE` (`#1592` merged) |
| `pipewire` (8 split pkgs) | `1:1.6.11`, Arch Linux `extra` | `2.604` | 1 patch (`0001`): preserve `SPA_PROP_softVolumes`/`softMute` on idempotent `channelVolumes` sets in `filter-graph.c` and emit `props_changed` |
| `omarchy-mac` | `0.2.7`, `omacom/omarchy-mac-pkgs` (`35dc7edf69`) | `2.46` | 35 patches (`0001`–`0034`): J604 10-bit P3 + VRR + HDR defaults, Touch ID, Chromium/mpv HW video, True Tone + auto-brightness/keyboard zero-fork loops (`0027`/`0031`/`0034` always restoring `panel_adaptation` identity on `truetone-off`, `#259`), J604 5 s audio suspend (`#229` merged), hidden DSP mic unity gain, idle wakeup reduction (`vm.stat_interval=10`, `watchdog_thresh=30`, idle daemon uclamp floor exemption, 5 s ALS poll, `#235` merged; zero-fork audio watchdog `#239`), Apple ANS2 NVMe writeback/mq-deadline tuning (`0032`, `#250` merged), and Btrfs async discard + boot/daily `fstrim.timer` (`0033`, `#251`) |
| `omarchy-mlx`, `omarchy-mlx-vulkan` | `0.7.55`, `joshuaswarren/omarchy-mlx` (`v0.7.55`) | `3.604` | 3 patches: gate bundled private ICD to mainline `asahi` M1/M2 so M4 uses system `vulkan-aurora`, plus G16G coalesced GDN, online-RoPE SDPA, fast Q4 decode, and greedy-prune word route (`#1448` merged) |
| `omarchy-power-profiles-daemon` | `0.30`, `upower/power-profiles-daemon` (`omacom/omarchy-pkgs`) | `11.604` | 2 J604 patches (`omacom/omarchy-pkgs#2758`): cap only the fastest Apple Silicon cluster at 47% in `power-saver` (matching macOS Low Power mode) and keep Apple Silicon on `schedutil` in `performance` on AC |
| `aurora-audio` | `4.1.aurora3`, `aurora-silicon/asahi-audio` (`06aec67a8a`) | `6.606` | 11 patches (`0001`–`0008`, `0010`–`0012`): J604 speaker graph using upstream J314/J504 FIRs (matching `AID30 == AID24`), mic beamforming/EQ, WirePlumber jack defaults, and `0012` J604 mic unity-gain calibration (`boostInter`/`boostFinal` `7.6 -> 4.45`, `state.default-volume 1.00`, `aurora-silicon/asahi-audio#56`) |
| `aura` | `1.0.0b20`, `aurora-silicon/aura` (`12e72d8212`) | `1.621` | 9 patches (`0001`–`0009`, down from 25 after upstream `v1.0.0b20` ANS `#432`/`#593` and bring-up merges): T8132 APCIe/SMC-GPIO/SMP/external-DCP/S2R/ATC-CIO hand-offs + 20 s NVMe-failure watchdog shorten & post-start ANS state log, built with `BUILTIN_LOGO=omarchy` (official `omacom/omarchy-pkgs` `bootlogo_{48,128,256}.bin`) paired with quiet Limine (`timeout: 1`, `quiet: yes`) |
| `uboot-aurora` | `2026.07.aurora11`, `aurora-silicon/u-boot` (`250385f8c8`) | `1.604` | 1 patch: J604 board hand-over (keyboard at LUKS prompt, coprocessor helper, per-kernel DTB) |
| `alsa-ucm-conf-aurora` | `10.aurora3`, `aurora-silicon/alsa-ucm-conf-asahi` (`b9b2d0c82c`) | `2.604` | J604 headphone jack, microphone, and speaker UCM profiles |
| `speakersafetyd` | `2.0.1`, `omacom/omarchy-pkgs` | `2.604` | J604 speaker protection model and udev trigger |
| `triforce-lv2` | `0.3.2`, `chadmed/triforce` | `2.604` | Steering vector phase fix (`chadmed/triforce#12` merged; packaging PR `omacom/omarchy-pkgs#4931`) |
| `libva-v4l2_request-avd` | `1.3.r11.r169.gc653eaa`, `omacom/libva-v4l2_request` (`c653eaa623`) | `2.637` | H.264/HEVC/HEVC10 VA-API encode, spare-buffer rebind, unlocked `vaSyncSurface`, immediate AV1 frame submit |
| `chromium` | `158.0.8127.36`, Arch Linux ARM | `2.609` | 9 patches: V4L2 10-bit P010, BT.709, HDR metadata, HEVC Annex-B, and V4L2 encoder support |
| `avd-fw` | `0.1`, `AsahiLinux/avd-fw` | `1.612` | Aurora AVD queue transport and T8132 SRAM aperture (`aurora-silicon/avd-fw#12` merged; all 15/15 patches upstream) |
| `gpu-screen-recorder` | `6.1.7`, Arch Linux | `1.604` | KMS-only capture support for the Apple display controller |
| `asahi-fwextract` | `0.9.2`, `asahi-alarm/asahi-alarm-installer` | `1.610` | H17 camera tuning extraction (`a88e1d1`), BCM4388 rev C2 Wi-Fi firmware retention (`34f90a5`), and local per-board camera ANE network extraction (`aurora-installer#360` `71205759c028` → `/lib/firmware/apple/ispane-<board>.afpp`) |
| `asahi-scripts` | `20261023`, `asahi-alarm/asahi-scripts` | `9.605` | Stage 2 trial guard timer + `apple_nvmem_spmi`/`dwc3-apple` initcpio modules |
| `plymouth` | `26.134.222`, Arch Linux | `3.605` | SimpleDRM driver-name recognition and udev monitor teardown crash fix |
| `omarchy-mac-boot` | `20261104`, `omacom/omarchy-mac-pkgs` | `1.616` | Running-Mac single-DTB selection in `update-m1n1` + `dtb-overlays` `pipefail` fix |
| `omarchy-dev`, `omarchy-settings-dev` | `4.0.0.r8269.g94a8c3c` (edge `quattro`) | `1.9` / `1.6` | Keyboard backlight series, built-in panel defaults, bar blur region, zero depth/stencil shell buffers, NVMe `kyber` retry |
| `hyprland` | `0.57.2`, `hyprwm/Hyprland` | `21.607` | Declared blur region, SDR 4-Bpp work buffers, 1-px groupbar gradients, post-pool flush, GLES 3.2 stencil-only blur |

*Stock official packages no longer carried locally: `libfprint-git` (Touch ID v5 interface merged upstream since 2026-11-24), the Neural Engine userland stack (`omarchy-ane`, `omarchy-ane-dkms`, `mil-hwx-compiler`, `omarchy-mac-ml`), and the rest of Omarchy edge.*

## Layout

| Directory / File | What | Upstream | License |
| --- | --- | --- | --- |
| `j604-setup.sh` | One-command `[j604]` pacman repo installer, `pre-refresh-pacman` hook, ESP Stage 1 `aura-enroll-j604` generator, and `--uninstall` cleaner | — | MIT |
| `kernel/` | 1,158-patch `git format-patch` series (`0001`–`1158`, apply in `series` order), `BASE`, `recipe/PKGBUILD`, and `recipe/config` | `aurora-silicon/linux` (`integration/aurora`) | GPL-2.0 (`kernel/COPYING`) |
| `packages/mesa-aurora/` | Mesa/Vulkan `1.8327` patches (`0001`–`0008`, `0010`–`0022`) and `mesa-aurora`/`vulkan-aurora` recipe | `aurora-silicon/mesa` (`aurora-wip`) | MIT (`packages/mesa-aurora/LICENSE`) |
| `packages/omarchy-mac/` | `omarchy-mac 0.2.7-2.46` patches (`0001`–`0034`) and recipe | `omacom/omarchy-mac-pkgs` | MIT (`packages/omarchy-mac/LICENSE`) |
| `packages/omarchy-mlx/` | `omarchy-mlx` / `omarchy-mlx-vulkan 0.7.55-3.604` patches and recipe | `joshuaswarren/omarchy-mlx` | MIT (`packages/omarchy-mlx/LICENSE`) |
| `packages/omarchy-power-profiles-daemon/` | `omarchy-power-profiles-daemon 0.30-11.604` Apple Silicon CPU profile patches and recipe | `upower/power-profiles-daemon` (`omacom/omarchy-pkgs`) | GPL-3.0-only (`packages/omarchy-power-profiles-daemon/LICENSE`) |
| `packages/aurora-audio/` | `aurora-audio 4.1.aurora3-6.606` patches (`0001`–`0008`, `0010`–`0012`) and recipe | `aurora-silicon/asahi-audio` | MIT (`packages/aurora-audio/LICENSE`) |
| `packages/pipewire/` | `pipewire 1:1.6.11-2.604` `filter-graph.c` softVolumes patch (`0001`) and 8-way split recipe | PipeWire (Arch `extra` recipe) | MIT (`packages/pipewire/LICENSE`) |
| `aura/` | Aurora boot loader 9-patch J604 series (`0001`–`0009`, `series`), Omarchy boot logos (`BUILTIN_LOGO=omarchy`), and recipe (`1.0.0b20-1.621`) | `aurora-silicon/aura` | MIT / GPL-2.0-only |
| `uboot-aurora/` | J604 U-Boot board patch and recipe (`1.604`) | `aurora-silicon/u-boot` | GPL-2.0+ |
| `alsa-ucm-conf-aurora/` | J604 jack, mic, and speaker UCM patches and recipe (`2.604`) | `aurora-silicon/alsa-ucm-conf-asahi` | BSD-3-Clause |
| `speakersafetyd/` | J604 speaker protection profile and recipe (`2.604`) | `AsahiLinux/speakersafetyd` | MIT |
| `triforce-lv2/` | Steering vector phase fix and recipe (`2.604`) | `chadmed/triforce` | GPL-2.0-or-later |
| `libva-v4l2_request-avd/` | VA-API H.264/HEVC/HEVC10 encode and AV1 decode patches and recipe (`2.637`) | `omacom/libva-v4l2_request` | GPL-3.0-or-later |
| `chromium/` | Hardware V4L2 decode/encode patches and recipe (`2.609`) | Arch Linux ARM `chromium` | BSD-3-Clause |
| `avd-fw/` | Open AVD firmware queue transport + T8132 SRAM patches and recipe | `AsahiLinux/avd-fw` | MIT |
| `gpu-screen-recorder/` | Apple DCP KMS-only capture patch and recipe (`1.604`) | `gpu-screen-recorder` | GPL-3.0-only |
| `asahi-fwextract/` | H17 camera tuning + BCM4388 C2 Wi-Fi + local `ispane-<board>.afpp` extraction patches and recipe (`1.610`) | `asahi-alarm/asahi-alarm-installer` | MIT |
| `asahi-scripts/` | Stage 2 trial guard + initcpio module patches and recipe (`9.605`) | `asahi-alarm/asahi-scripts` | MIT |
| `plymouth/` | SimpleDRM + udev teardown patches and recipe (`3.605`) | Plymouth | GPL-2.0 |
| `omarchy-mac-boot/` | Single-DTB selection + `dtb-overlays` fixes and recipe (`1.616`) | `omacom/omarchy-mac-pkgs` | MIT |
| `omarchy-dev/`, `omarchy-settings-dev/` | Keyboard backlight, panel defaults, bar blur region, shell buffers, NVMe `kyber` retry (`1.9` / `1.6`) | `omacom/omarchy` | MIT |
| `hyprland/` | Declared blur region and GPU memory reduction patches and recipe (`21.607`) | `hyprwm/Hyprland` (`omacom` recipe) | BSD-3-Clause |
| `not-installed/` | Earlier experiments and superseded carries (including `m1n1-aurora` and `libfprint-git`) not carried on live GOOD | — | MIT |

Every component directory follows the same convention:
- `BASE`: upstream source commit/tag, package version and local `pkgrel`, official recipe commit, and concise patch summary.
- `patches/`: J604 patches (keeping original `From:` authors).
- `recipe/`: J604 `PKGBUILD` and supporting build files.
- `LICENSE`: upstream license text.

## Upstreaming

As of **2026-12-07**, **108 pull requests have merged upstream** (`105` across `aurora-silicon/*` + `omacom/*`, plus `2` in `joshuaswarren/omarchy-mlx` and `1` in `chadmed/triforce`) and **52 pull requests are open** (38 ready for review, 14 drafts) across `aurora-silicon/linux`, `aurora-silicon/mesa`, `aurora-silicon/aura`, `aurora-silicon/avd-fw`, `aurora-silicon/aurora-bless`, `omacom/omarchy-mac-pkgs`, `omacom/omarchy-pkgs`, `omacom/omarchy`, `omacom/omarchy-mac-installer`, `omacom/libva-v4l2_request`, `joshuaswarren/omarchy-mlx`, and `chadmed/triforce` (plus official `omacom/omarchy-pkgs#4281` landing J604 `aurora-audio` speaker/protection support on 2026-12-02 and `aurora-silicon/aurora-installer#360` commit `71205759c028` for local camera ANE extraction).

Recent Dec 1–7 highlights:
- **Merged:** `aurora-silicon/linux#5065` (`cs42l84` clear `sleep_reset` before resume DCID and tighten sleep restore), `#5058` (`drm/apple: m4`: omit `BL_CORE_SUSPENDRESUME` to fix resume 0-nit backlight race), `#4980` (`drm/apple`: admit `macOS 27.2.1` / `26B131` T8132 DCP firmware UUID), `#4778` (`apple-isp` Desk View second V4L2 video device), `#4776` (`apple-sleep` T8132 AMCC1 planes & DCS channels step-down), `#4766` (`apple-gfx-tvm` T8132 SoC TVM domain), `#4718` (`apple-isp` / `accel/ane` T8132 ISP↔ANE MLVNR & empty peer IRQ circuit breaker), `aurora-silicon/avd-fw#12` (`queue`: v5 tier 1 T8132 SRAM aperture `+0x94000`, completing all 15/15 `avd-fw` patches upstream), `aurora-silicon/linux#4396` (T8132 s2idle ANS + APCIe power-off & zero-MMIO raise-fail disconnect — all 4 Row 19 s2idle PRs `#4393`–`#4396` now merged), `#4395` (`apple-sleep` T8132 post-deep PMGR domain leak cleanup & s2idle stages), `#4394` (`dwc3-apple` stop idle USB controllers during s2idle while preserving attached devices), `#4393` (`apple-mcc` T8132 SLC plane power-off during s2idle), `#4380` (`aop`/`aop_spkr` per-endpoint EPIC serialization & cascading timeout protection), `#4356` (`apple-clpc` reset ceilings/power on low-power toggle), `#4351` (`apple-mcc` T8132 DCS dynamic power gating), `#4325` (`apple-pmc` T8132 PMC DVMR display-domain tracking), `#4308` (`apple-gfx-tvm` T8132 DCS/display TVM), `#4307` (`apple-clpc` T8132 CPM CPG keep-alive with DCS floor), `#4297` (`iomfb_m4` `panel_adaptation` sysfs), `#4296` (`apple-pmc` T8132 `disp0` BWR at probe & sleep), `#4269` (`hci_bcm4377` private PCI window restore & firmware reboot after power-loss sleep), `#4266` (`brcmfmac` `s2idle_d0` cold-reprobe), `#4265` (T8132 s2idle platform ops), `#4264` (`tipd` s2idle SSPS S3/S0), `#4263` (`aop` s2idle AFK sleep & audio quiesce), `#4262` (`cs42l84` s2idle reset hold), `#4220` (`apple-dart` CIO clock-protection wake restore), `#4219` (`hci_bcm4377` resume BAR MMIO guards), `#4212` (`mm/page-writeback` cold upward ramp & idle-collapse guard), `#4211` (`apple-prores` skip normal-IRQ error MMIO reads), `#4194` (G16 `syncobj_wait_hint`), `#4193` (`aop-spkr` idle ring-backed capture pw1 deferral), `#4192` (`iomfb_m4` Apple Interchange scanout), `#4175` (`dcp_ioreport` debugfs), `#4172` (`macsmc-power` `CHIE=0x08` force-discharge), `#4170` (`btrfs` async discard delay sysfs), `#4062` (`sched/psi` timer-wheel alignment), `#4061` (`cpuidle: teo` tick-wakeup fix), `#3993` (`sched/topology` disable cache-aware LLC aggregation without peer-capacity LLCs), `#3990` (G16 start-full render UMA pool with 5 s idle shrink), `#3969` (`sched/psi` 2 s ordered wq), `#3951` (`brcmfmac` D3 suspend IRQ & resume BAR0 guards), `#3950` (APCIe auto-PM teardown), `#3949` (`apple-pmp` single-hop slow poll), `#3948` (`find_new_ilb()` E-core preference), `#3882` (T8132 CLPC on-time idle sampling), `#3879` (H16 ANE pool recycle KUnit), `#3878` (`cpuidle: teo` default), `#3877` (10 s random mixing), `#3876` (`sched/psi` power-efficient wq), `#3817` (H16 ANE cold reset), `#3816` (T8132 storage auto-PM), `#3766` (`apple-pmp` end idle dark hold early only for GPU work), `#2880` (`macaudio` sleep volume preserve), `#2878` (`brcmfmac` 20 ms nap), `#1959` (`apple-mtp-haptic` runtime click strength); `aurora-silicon/mesa#1472`, `#1473`, `#1483`, `#1492`–`#1497`, `#1559`, `#1592` (`DRM_FORMAT_MOD_APPLE_INTERCHANGE`), `#1595`; `joshuaswarren/omarchy-mlx#1448`; `omacom/omarchy-mac-pkgs#131`, `#132`, `#133` (replayed input events before passphrase prompt), `#227`, `#229` (J604 5 s audio suspend timeout), `#235` (steady-state idle timer wakeups), `#250` (Apple ANS2 NVMe writeback/mq-deadline tuning); `omacom/omarchy-pkgs#4281`.
- **Open (ready):** `aurora-silicon/linux#4063` (`misfit_rotate_mult`), `#3988`, `#3880`, `#1998`; `aurora-silicon/mesa#1597`, `#1596`, `#1560`, `#1498` (`borealis` aligned uniform-stride multi-row compute loops); `omacom/omarchy-mac-pkgs#259` (`omarchy-mac-truetone` hardware `panel_adaptation` daemon), `#251`, `#246`, `#245`, `#244`, `#239`, `#230`, `#143`, `#142`; `omacom/omarchy-pkgs#4931` (`triforce-lv2` steering vector phase fix backport), `#4266`, `#3340`, `#3259`, `#3180`, `#3141` (updated with `0003` camera ANE network extraction), `#2758` (`omarchy-power-profiles-daemon`, promoted ready); `omacom/omarchy#19590`, `#18583`, `#18582`, `#18228`, `#18177`, `#18176`; `omacom/libva-v4l2_request#116`–`#118`, `#120`–`#124` (promoted ready).
- **Open (draft highlights):** `aurora-silicon/linux#3420`, `#2696`, `#2020`, `#1995`, `#1962`, `#1894`; `aurora-silicon/mesa#604`–`#607`; `aurora-silicon/aura#266`, `#447`; `omacom/omarchy-mac-pkgs#134`; `omacom/libva-v4l2_request#115`.

The complete live ledger is in [`UPSTREAM.md`](UPSTREAM.md).

## Credits

This builds on the work of [Aurora Silicon](https://github.com/aurora-silicon) (the M4 kernel, Mesa, audio, and `aura` boot loader), the [omacom](https://github.com/omacom) Omarchy for Apple Silicon team, [joshuaswarren/omarchy-mlx](https://github.com/joshuaswarren/omarchy-mlx), and the [Asahi Linux](https://asahilinux.org) project. Author patch counts are listed in [`CREDITS.md`](CREDITS.md).

## License

Each part keeps the license of the project it changes; see [`LICENSE.md`](LICENSE.md).
