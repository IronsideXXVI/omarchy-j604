# Credits

Patches in this repository by author (counted from each patch's `From:` line across component `patches/` directories as of 2026-12-08, kernel `1.1717` + `aura 1.0.0b20-1.621` [9 carries, down from 25] + `asahi-fwextract 0.9.2-1.610` + Mesa `1.8327` + PipeWire `1:1.6.11-2.604` + `omarchy-mac 0.2.7-2.46` + `omarchy-mlx 0.7.55-3.604` + `aurora-audio 4.1.aurora3-6.606` + `omarchy-power-profiles-daemon 0.30-11.604`). Many are other people's work, carried unchanged with their authorship from Aurora Silicon, the Asahi Linux project, Omarchy, `omarchy-mlx`, and the Omarchy for Apple Silicon contributors. Thank you.

Since kernel 7.3 (local `1.703`), Aurora's 7.3 base (`da8e1acf3656`) already contains much of the earlier bring-up work under its authors' names upstream. As of `1.1717` (`6f9905626b48`, tree `9527f29ce7a1`), the carried kernel series is 1,158 patches (`0001`–`1158`: adding upstream-merged `drm/apple` framebuffer damage commit `#2797` in `1158` for Plymouth LUKS / fbcon under M4 DCP Hardware Replay atop `1.1716`'s M4 resume 0-nit backlight fix `#5058` in `1151`, AOP speaker/audio DMA and error-path fixes `#3619`/`#2800`/`#4380`/`#4862` in `1152`–`1156`, and CS42L84 post-sleep init-write restore / ring-detect / DCID fix `#5065` in `1157`).

Kernel patch `0157` folds the rest of the `1.617` J604 series into one integration commit; its authors are those of the `1.617` series, which the git history of `kernel/` preserves (kernel `1.617` was added in commit `4407a2a`). With `1.800` the series moved to a newer Aurora base, and 19 patches already upstream left the series (`kernel/RENUMBER.md`); they are credited there under their authors' names.

| Author | Patches |
| --- | ---: |
| Dylan Ironside | 1159 |
| Bartosz Nitka | 34 |
| Ryan Murray | 32 |
| Erik Bourget | 31 |
| RJ Skerry-Ryan | 8 |
| Sean Dolbec | 6 |
| Diljit Singh | 6 |
| DjDeveloperr | 4 |
| AxxzyWasTaken | 3 |
| Daniel Fernau | 2 |
| Naeem Malik | 2 |
| Lucas Goossen | 2 |
| Eduard Moldovan | 2 |
| Neal Gompa | 1 |
| Jonathan Goyvaerts | 1 |
| Rolando Trevino | 1 |
| Stepan Gulyaev | 1 |
| nekolyanich | 1 |
| twobip | 1 |
| Nick | 1 |

Additional credits:

- Upstream `aurora-silicon/linux` PR #3293 and upstream `apple-pmp-thermal` 100 ms unbound slow-poll / SMC key-cache work (Aurora Silicon contributors), synced into kernel `1.1684` (`1033`, `1034`).
- `packages/omarchy-mlx/`: built on Joshua Warren's [omarchy-mlx](https://github.com/joshuaswarren/omarchy-mlx) (`v0.7.55`), with our G16G decode defaults merged upstream in [joshuaswarren/omarchy-mlx#1448](https://github.com/joshuaswarren/omarchy-mlx/pull/1448).
- Built-in panel defaults (`omarchy-settings-dev/patches/disp-0201`) follow `omacom/omarchy#10549` by `j-c-m`, which set `cm = "dp3"` for the Dell XPS OLED panel.
- Historical `libfprint-git/patches/aurora-touchid-v5.patch` (archived at commit `b26ce96`, see `not-installed/README.md`) carried patches 0004 and 0005 from `aurora-silicon/aurora-sep-userspace` (now in the official `omacom/omarchy-pkgs` package since 2026-11-24).
- `packages/omarchy-power-profiles-daemon/` builds on upstream `power-profiles-daemon 0.30` and the official `omacom/omarchy-pkgs` recipe, adding Apple Silicon low-power and `schedutil` patches (`omacom/omarchy-pkgs#2758`).
- `libva-v4l2_request-avd/patches/recipe-aurora-alias.patch` carried Ryan Murray's `aurora_drv_video.so` alias (`aurora-silicon/alarm-aurora aedcf240ca91`, also proposed as `omacom/omarchy-pkgs#2375` by `edimoldovan`, now in the official package since pkgrel 2).
- `packages/aurora-audio/` uses the upstream J314/J504 speaker FIRs from `aurora-silicon/asahi-audio` (The Asahi Linux Contributors / Aurora Silicon); J604 speakers/protection also landed in official `omacom/omarchy-pkgs#4281` (Marcelo Alcantara, merged 2026-12-02).
- `packages/mesa-aurora/` carries upstream Mesa (`aurora-silicon/mesa aurora-wip`), including `aurora-silicon/mesa#1470` (Ryan Murray) in `0014` alongside J604 G16G fragment, compute, memory, and Apple Interchange scanout patches.
- `packages/pipewire/` patches upstream PipeWire (`1.6.11`, Wim Taymans and PipeWire contributors).
- `asahi-fwextract/` carries upstream `aurora-silicon/aurora-installer` commits (`a88e1d1` H17 camera tuning, `34f90a5` BCM4388-C2 Wi-Fi, and `71205759c028` by Ryan Murray for local `ispane-<board>.afpp` extraction from the user's own macOS volume).
