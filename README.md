# Omarchy on the MacBook Pro 14-inch (M4, 2024): J604 bring-up

This repository is the working set for running [Omarchy](https://github.com/omacom/omarchy) on the Apple MacBook Pro 14-inch with the base M4 chip (`Mac16,1`, board `J604`, SoC `T8132`, the same SoC as the M4 MacBook Air `J713`/`J715`). It is part of the Omarchy for Apple Silicon effort, measured row by row against native bare-metal macOS on the same Mac.

> **Live Parity Board (2026-12-02):** **97.5%** parity score across scored rows (**30/65 DONE**, **48/65 read**, 0 rows below 70%). See the full row-by-row table and measurements in **[`PARITY-NOW.md`](PARITY-NOW.md)** and the chronological release log in **[`STATUS.md`](STATUS.md)**.

![Parity Graph](PARITY-NOW.png)

## Live Release Status (2026-12-02)

Installed package set `1c69104f7d22749f` (956 packages on the official Omarchy **edge** channel):

- **Kernel (GOOD):** `linux-aurora-next` `7.3.0.aurora1-1.1684` (commit `b5f9a76c09ce`, 1,034 patches over `aurora-silicon/linux da8e1acf3656`; primary `linux-aurora` slot at `1.1683` `3041bb5af6a0`)
- **Graphics / Vulkan:** `mesa-aurora` & `vulkan-aurora` `1:26.3.0_devel.20261122.232644.e705eca833f-1.8323` (24 patches over `omacom/mesa e705eca833f`)
- **Audio stack:** `pipewire` (8 split packages) `1:1.6.11-2.604`, `aurora-audio` `4.1.aurora3-6.605`, `alsa-ucm-conf-aurora` `10.aurora3-2.604`, `speakersafetyd` `2.0.1-2.604`, `triforce-lv2` `0.3.2-2.604`
- **Platform & ML:** `omarchy-mac` `0.2.7-2.42`, `omarchy-mlx` & `omarchy-mlx-vulkan` `0.7.55-3.604`, `omarchy-power-profiles-daemon` `0.30-11.604`, `hyprland` `0.57.2-21.607`

## Bare-Metal Parity Highlights (J604 Omarchy vs Native macOS)

All numbers below are measured like-for-like (`n=10` unless noted, screen unlocked and on) on the same J604 running Omarchy against its own bare-metal macOS install. Full methodology, sample spreads, and all 65 rows live in [`PARITY-NOW.md`](PARITY-NOW.md).

| Area | Row | Native macOS | Omarchy J604 | % of macOS | State |
| --- | --- | ---: | ---: | ---: | --- |
| **GPU & Vulkan (G16G)** | Row 6 — GPU compute (`c1`) | 158.47 µs | 157.79 µs | **100.4%** | DONE |
| | Row 7 — GPU render (`rh64`) | 249.33 µs | 250.16 µs | **99.7%** | PCT |
| | Row 8 — GPU idle power-off (`n=30`) | 100.00% | 100.00% | **100.0%** | DONE |
| | Row 61 — Game FPS (Quake `w720.demo2`) | 1124.5 fps | 1235.9 min / 1390.3 med | **109.9%+** | DONE |
| | Row 59 — Idle GPU RAM footprint | 257.4 MiB | 244.47 MiB | **105.3%** | DONE |
| **ML & LLM Inference** | Row 64 — MLX decode (`omarchy-mlx 0.7.55-3.604`) | 85.70 tok/s | 89.41 tok/s | **104.3%** | DONE |
| | Row 62 — `llama.cpp` GPU `pp512` (Vulkan vs Metal) | 1610.09 tok/s | 1509.82 tok/s (`tg128` 92.49) | **93.8%** | PROV |
| | Row 65 — ANE inference (stock 1000 ms idle-off) | 141.05 µs p50 | 145.45 µs p50 | **97.0%** | PCT |
| **Display, XDR & ProMotion** | Row 16 — XDR / HDR headroom (300 s / 10 s) | 11.283x | 11.428x (`10/10` PQ) | **101.3%** | DONE |
| | Row 10 — Backlight + local dimming (black PBLR) | 286.9 mW | 282.3 mW | **101.6%** | DONE |
| | Row 17 — ProMotion 120 Hz video cadence | 8.333 ms | 8.3330 ms (`240/240`) | **100.0%** | PROV |
| | Rows 13–15 — Calibration, True Tone, Auto-brightness | D65 ICC (`max Δxy 0.0006`) | Match | **MATCH** | DONE |
| **Media Engines** | Row 39 — ProRes 4K decode (`LONG 4k`) | 1626.4 fps | 1585.4 fps | **97.5%** | PCT |
| | Row 35 — Decode HEVC10 4K | 4038.05 ms | 4020.00 ms | **100.4%** | DONE |
| | Row 36 — Decode H.264 / AV1 | 4346.65 ms | 4334.20 ms (AV1 100.2–100.5%) | **100.3%** | DONE |
| | Row 37 — Encode H.264 / HEVC | 61.10 fps | 61.20 fps (HEVC10 104.5%) | **100.2%** | DONE |
| | Row 38 — Hardware JPEG decode (`apple-jpeg-dec`) | 374.6 Mpix/s | 1937.8 Mpix/s | **517.3%** | DONE |
| | Row 40 — Hardware scaler (`depth 1`) | 310.85 fps | 411.25 fps | **132.3%** | DONE |
| **Audio** | Row 43 — Speakers (`pipewire 2.604` + `aurora-audio 6.605`) | -40.27 dBFS | -23.83 dBFS (6/6 amps, 0 faults) | **663.7%** | PROV |
| | Row 44 — Microphones (unity hidden DSP gain) | -54.86 dBFS | -55.47 dBFS floor | **107.2%** | PROV |
| **CPU, Power & Wireless** | Row 18 — Idle desktop power (140 nits, PSTR) | 4205.7 mW | 3960.2 mW | **106.2%** | DONE |
| | Row 5 — Energy mode efficiency (balanced) | 3240.8 MIPS/W | 3317.85 MIPS/W (`power-saver` 4627) | **102.4%** | DONE |
| | Row 3 — CPU all-core efficiency (`pwrspin`) | 3715.0 MHz/W | 3678.1 MHz/W | **99.0%** | PCT |
| | Row 63 — 7-Zip control (`mt1`) | 11264.5 | 11225.5 (`4464 MHz` 100%) | **99.7%** | PCT |
| | Row 1 — CPU idle on AC (`PHPC`) | 705.1 mW | 730.5 mW | **96.5%** | PCT |
| | Row 4 — CPU benchmark (`int10`) | 5193.9 | 4994.0 | **96.2%** | PCT |
| | Row 47 / 58 — Wi-Fi throughput & idle power | 552.1 Mbit/s / 123.9 mW | 583.7 Mbit/s / 105.7 mW | **105.7% / 117.2%** | DONE |
| | Row 20 / 57 — Deep sleep RTC wake & input resume | 10/10 | 10/10 | **MATCH** | DONE |
| **Open Gaps (<90%)** | Row 23 — Ports idle power (`PPSR`) | 188.8 mW | 246.4 mW | **76.6%** | PCT |
| | Row 2 — CPU idle wakeups | 92.85 /s | 114.58 /s (down from 207.60 /s) | **81.0%** | PCT |
| | Row 12 — Display SoC rail power (`PMVR`) | 1849.6 mW | 2095.4 mW | **88.3%** | PCT |

*Nine hardware rows require physical interaction (MagSafe/PD charging, USB-C data speed, USB4/Thunderbolt, external display, Touch ID, headphone jack, Bluetooth pairing, trackpad haptics, physical wake sources) and are scheduled for hands-on testing. Formal Khronos GL/Vulkan CTS conformance has not yet been run; every release passes pixel-identity, 5-codec 4K60 bit-exact VA-API decode, GL/Vulkan smoke, and zero-GPU-fault checks. Dated host-tool checks are in [`M1-TOOLS-GATE.md`](M1-TOOLS-GATE.md).*

## Principle

The J604 runs the official Omarchy **edge** channel (`omarchy-channel-set edge`): `omarchy-dev` and `omarchy-settings-dev` built from `quattro`, official `omarchy-mac`, Aurora's [linux-aurora](https://github.com/omacom/linux-aurora) kernel, and Aurora's [aura](https://github.com/aurora-silicon/aura) boot loader and U-Boot.

This repository carries only clean, rebuildable patches on top of official recipes using local `pkgrel` values (`.604`/`.605`/`.42`/etc.) so official updates replace each carry naturally once its upstream PR merges. Changes go upstream one topic per PR across `aurora-silicon/*`, `omacom/*`, `joshuaswarren/omarchy-mlx`, and `chadmed/triforce` (see [`UPSTREAM.md`](UPSTREAM.md)). Earlier non-installed experiments are documented in [`not-installed/README.md`](not-installed/README.md).

## Install / Rebuild

There are no prebuilt binaries, Apple firmware files, or device dumps in this repository. Firmware is extracted on the Mac itself at install time via the official installer flow.

To rebuild any component from source:

1. Start from the official recipe named on line 3 of that component's `BASE` file.
2. Copy the component's `recipe/` files over it (for `kernel/`, also place `kernel/patches/*.patch` alongside `kernel/recipe/PKGBUILD`).
3. Run `makepkg`.

## Carried Package Versions (Live GOOD `1c69104f7d22749f`)

| Package | Official base | Local `pkgrel` | Summary of J604 carry |
| --- | --- | --- | --- |
| `linux-aurora-next`, `linux-aurora-next-headers` (live GOOD; `linux-aurora` slot at `1.1683`) | 7.3.0.aurora1, `aurora-silicon/linux` `integration/aurora` (`da8e1acf3656`) | `1.1684` | 1,034 patches (`0001`–`1034`) + `CONFIG_HZ=250`, `RCU_LAZY`, `WQ_POWER_EFFICIENT_DEFAULT`, `CPU_IDLE_GOV_TEO_DEFAULT`: J604 DT/devices, XDR 300 s/10 s peak budget, ProMotion highpri commit & BLM settle, G16G UMA 5 s shrink & `g16_idle_decay`, H16 ANE cold reset & arena reclaim, ProRes decode + floor hold, CLPC 15.5 W / on-time idle / deferrable timers (`#3293`), `apple-pmp-thermal` 100 ms unbound slow poll + SMC key cache |
| `mesa-aurora`, `vulkan-aurora` | `1:26.3.0_devel.20261122`, `omacom/mesa` (`e705eca833f`) | `1.8323` | 24 patches (`0001`–`0032`): P010/P012/P016 depth, G16G blend/border-twin/mip-CS/idle-buffer trims, plus G16G Vulkan compute compiler passes (bounded SSBO vectorization, loop versioning, native AGX3B `int2flt`/`shuffle_xor`, shared-index canonicalization, epilogue sinking, disjoint local DAG, upstream `#1494`–`#1497` soundness fixes) |
| `pipewire` (8 split pkgs) | `1:1.6.11`, Arch Linux `extra` | `2.604` | 1 patch (`0001`): preserve `SPA_PROP_softVolumes`/`softMute` on idempotent `channelVolumes` sets in `filter-graph.c` and emit `props_changed` |
| `omarchy-mac` | `0.2.7`, `omacom/omarchy-mac-pkgs` (`35dc7edf69`) | `2.42` | 30 patches (`0001`–`0029`): J604 10-bit P3 + VRR + HDR defaults, Touch ID, Chromium/mpv HW video, True Tone + auto-brightness/keyboard zero-fork loops, J604 5 s audio suspend, hidden DSP mic unity gain, idle wakeup reduction (`vm.stat_interval=10`, `watchdog_thresh=30`) |
| `omarchy-mlx`, `omarchy-mlx-vulkan` | `0.7.55`, `joshuaswarren/omarchy-mlx` (`v0.7.55`) | `3.604` | 3 patches: gate bundled private ICD to mainline `asahi` M1/M2 so M4 uses system `vulkan-aurora`, plus G16G coalesced GDN, online-RoPE SDPA, fast Q4 decode, and greedy-prune word route (`#1448` merged) |
| `aurora-audio` | `4.1.aurora3`, `aurora-silicon/asahi-audio` (`06aec67a8a`) | `6.605` | 10 patches (`0001`–`0008`, `0010`–`0011`): J604 speaker graph using upstream J314/J504 FIRs (matching `AID30 == AID24`), mic beamforming/EQ, WirePlumber jack defaults |
| `aura` | `1.0.0b13`, `aurora-silicon/aura` (`f0f180afe5`) | `1.619` | 25 patches: T8132 DT/APCIe/SIO/ANE/ANS/S2R/ATC hand-offs |
| `uboot-aurora` | `2026.07.aurora11`, `aurora-silicon/u-boot` (`250385f8c8`) | `1.604` | 1 patch: J604 board hand-over (keyboard at LUKS prompt, coprocessor helper, per-kernel DTB) |
| `alsa-ucm-conf-aurora` | `10.aurora3`, `aurora-silicon/alsa-ucm-conf-asahi` (`b9b2d0c82c`) | `2.604` | J604 headphone jack, microphone, and speaker UCM profiles |
| `speakersafetyd` | `2.0.1`, `omacom/omarchy-pkgs` | `2.604` | J604 speaker protection model and udev trigger |
| `triforce-lv2` | `0.3.2`, `chadmed/triforce` | `2.604` | Steering vector phase fix (`chadmed/triforce#12` merged) |
| `libva-v4l2_request-avd` | `1.3.r11.r169.gc653eaa`, `omacom/libva-v4l2_request` (`c653eaa623`) | `2.637` | H.264/HEVC/HEVC10 VA-API encode, spare-buffer rebind, unlocked `vaSyncSurface`, immediate AV1 frame submit |
| `chromium` | `158.0.8127.36`, Arch Linux ARM | `2.609` | 9 patches: V4L2 10-bit P010, BT.709, HDR metadata, HEVC Annex-B, and V4L2 encoder support |
| `avd-fw` | `0.1`, `AsahiLinux/avd-fw` | `1.612` | Aurora AVD queue transport and T8132 SRAM aperture |
| `gpu-screen-recorder` | `6.1.7`, Arch Linux | `1.604` | KMS-only capture support for the Apple display controller |
| `asahi-fwextract` | `0.9.2`, `asahi-alarm/asahi-alarm-installer` | `1.609` | H17 camera tuning extraction and BCM4388 rev C2 Wi-Fi firmware retention |
| `asahi-scripts` | `20261023`, `asahi-alarm/asahi-scripts` | `9.605` | Stage 2 trial guard timer + `apple_nvmem_spmi`/`dwc3-apple` initcpio modules |
| `plymouth` | `26.134.222`, Arch Linux | `3.605` | SimpleDRM driver-name recognition and udev monitor teardown crash fix |
| `omarchy-mac-boot` | `20261104`, `omacom/omarchy-mac-pkgs` | `1.616` | Running-Mac single-DTB selection in `update-m1n1` + `dtb-overlays` `pipefail` fix |
| `omarchy-dev`, `omarchy-settings-dev` | `4.0.0.r8269.g94a8c3c` (edge `quattro`) | `1.9` / `1.6` | Keyboard backlight series, built-in panel defaults, bar blur region, zero depth/stencil shell buffers, NVMe `kyber` retry |
| `hyprland` | `0.57.2`, `hyprwm/Hyprland` | `21.607` | Declared blur region, SDR 4-Bpp work buffers, 1-px groupbar gradients, post-pool flush, GLES 3.2 stencil-only blur |

*Stock official packages no longer carried locally: `libfprint-git` (Touch ID v5 interface merged upstream since 2026-11-24), the Neural Engine userland stack (`omarchy-ane`, `omarchy-ane-dkms`, `mil-hwx-compiler`, `omarchy-mac-ml`), and the rest of Omarchy edge.*

## Layout

| Directory | What | Upstream | License |
| --- | --- | --- | --- |
| `kernel/` | 1,034-patch `git format-patch` series (`0001`–`1034`, apply in `series` order), `BASE`, `recipe/PKGBUILD`, and `recipe/config` | `aurora-silicon/linux` (`integration/aurora`) | GPL-2.0 (`kernel/COPYING`) |
| `packages/mesa-aurora/` | Mesa/Vulkan `1.8323` patches (`0001`–`0032`) and `mesa-aurora`/`vulkan-aurora` recipe | `omacom/mesa` / `aurora-silicon/mesa` | MIT (`packages/mesa-aurora/LICENSE`) |
| `packages/omarchy-mac/` | `omarchy-mac 0.2.7-2.42` patches (`0001`–`0029`) and recipe | `omacom/omarchy-mac-pkgs` | MIT (`packages/omarchy-mac/LICENSE`) |
| `packages/omarchy-mlx/` | `omarchy-mlx` / `omarchy-mlx-vulkan 0.7.55-3.604` patches and recipe | `joshuaswarren/omarchy-mlx` | MIT (`packages/omarchy-mlx/LICENSE`) |
| `packages/aurora-audio/` | `aurora-audio 4.1.aurora3-6.605` patches (`0001`–`0008`, `0010`–`0011`) and recipe | `aurora-silicon/asahi-audio` | MIT (`packages/aurora-audio/LICENSE`) |
| `packages/pipewire/` | `pipewire 1:1.6.11-2.604` `filter-graph.c` softVolumes patch (`0001`) and 8-way split recipe | PipeWire (Arch `extra` recipe) | MIT (`packages/pipewire/LICENSE`) |
| `aura/` | Aurora boot loader J604 patches and recipe (`1.619`) | `aurora-silicon/aura` | MIT / GPL-2.0-only |
| `uboot-aurora/` | J604 U-Boot board patch and recipe (`1.604`) | `aurora-silicon/u-boot` | GPL-2.0+ |
| `alsa-ucm-conf-aurora/` | J604 jack, mic, and speaker UCM patches and recipe (`2.604`) | `aurora-silicon/alsa-ucm-conf-asahi` | BSD-3-Clause |
| `speakersafetyd/` | J604 speaker protection profile and recipe (`2.604`) | `AsahiLinux/speakersafetyd` | MIT |
| `triforce-lv2/` | Steering vector phase fix and recipe (`2.604`) | `chadmed/triforce` | GPL-2.0-or-later |
| `libva-v4l2_request-avd/` | VA-API H.264/HEVC/HEVC10 encode and AV1 decode patches and recipe (`2.637`) | `omacom/libva-v4l2_request` | GPL-3.0-or-later |
| `chromium/` | Hardware V4L2 decode/encode patches and recipe (`2.609`) | Arch Linux ARM `chromium` | BSD-3-Clause |
| `avd-fw/` | Open AVD firmware queue transport + T8132 SRAM patches and recipe | `AsahiLinux/avd-fw` | MIT |
| `gpu-screen-recorder/` | Apple DCP KMS-only capture patch and recipe (`1.604`) | `gpu-screen-recorder` | GPL-3.0-only |
| `asahi-fwextract/` | H17 camera tuning + BCM4388 C2 Wi-Fi extraction patches and recipe (`1.609`) | `asahi-alarm/asahi-alarm-installer` | MIT |
| `asahi-scripts/` | Stage 2 trial guard + initcpio module patches and recipe (`9.605`) | `asahi-alarm/asahi-scripts` | MIT |
| `plymouth/` | SimpleDRM + udev teardown patches and recipe (`3.605`) | Plymouth | GPL-2.0 |
| `omarchy-mac-boot/` | Single-DTB selection + `dtb-overlays` fixes and recipe (`1.616`) | `omacom/omarchy-mac-pkgs` | MIT |
| `omarchy-dev/`, `omarchy-settings-dev/` | Keyboard backlight, panel defaults, bar blur region, shell buffers, NVMe `kyber` retry (`1.9` / `1.6`) | `omacom/omarchy` | MIT |
| `hyprland/` | Declared blur region and GPU memory reduction patches and recipe (`21.607`) | `hyprwm/Hyprland` (`omacom` recipe) | BSD-3-Clause |
| `libfprint-git/` | Historical Touch ID v5 carry (superseded by official package since 2026-11-24) | `libfprint` | LGPL-2.1-or-later |
| `not-installed/` | Earlier experiments not carried on live GOOD | — | MIT |

Every component directory follows the same convention:
- `BASE`: upstream source commit/tag, package version and local `pkgrel`, official recipe commit, and concise patch summary.
- `patches/`: J604 patches (keeping original `From:` authors).
- `recipe/`: J604 `PKGBUILD` and supporting build files.
- `LICENSE`: upstream license text.

## Upstreaming

As of **2026-12-02**, **43 pull requests have merged upstream** and **60 pull requests are open** (38 ready for review, 22 drafts) across `aurora-silicon/linux`, `aurora-silicon/mesa`, `aurora-silicon/aura`, `aurora-silicon/aurora-bless`, `omacom/omarchy-mac-pkgs`, `omacom/omarchy-pkgs`, `omacom/omarchy`, `omacom/omarchy-mac-installer`, `omacom/libva-v4l2_request`, `joshuaswarren/omarchy-mlx`, and `chadmed/triforce`.

Recent Dec 1–2 highlights:
- **Merged:** `aurora-silicon/linux#3878` (`cpuidle: teo` default), `#2880` (`macaudio` sleep volume preserve), `#2878` (`brcmfmac` 20 ms nap); `aurora-silicon/mesa#1473`, `#1483`, `#1492`, `#1493` (G16G/AGX3B compiler optimizations); `joshuaswarren/omarchy-mlx#1448` (G16G fast decode & word-route defaults); `omacom/omarchy-mac-pkgs#131`, `#132`, `#227`.
- **Open (ready):** `aurora-silicon/linux#3766`, `#3816`, `#3817`, `#3819`, `#3876`, `#3877`, `#3879`, `#3880`, `#3882`; `aurora-silicon/mesa#1472`, `#1494`–`#1498`; `omacom/omarchy-mac-pkgs#229`, `#230`, `#235`; `omacom/omarchy-pkgs#4265`, `#4266`.

The complete live ledger is in [`UPSTREAM.md`](UPSTREAM.md).

## Credits

This builds on the work of [Aurora Silicon](https://github.com/aurora-silicon) (the M4 kernel, Mesa, audio, and `aura` boot loader), the [omacom](https://github.com/omacom) Omarchy for Apple Silicon team, [joshuaswarren/omarchy-mlx](https://github.com/joshuaswarren/omarchy-mlx), and the [Asahi Linux](https://asahilinux.org) project. Author patch counts are listed in [`CREDITS.md`](CREDITS.md).

## License

Each part keeps the license of the project it changes; see [`LICENSE.md`](LICENSE.md).
