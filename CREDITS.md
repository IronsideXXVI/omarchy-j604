# Credits

Patches in this repository by author (counted from each patch's `From:` line across component `patches/` directories as of 2026-12-03, kernel `1.1691` + Mesa `1.8323` + PipeWire `1:1.6.11-2.604` + `omarchy-mac 0.2.7-2.45` + `omarchy-mlx 0.7.55-3.604` + `aurora-audio 4.1.aurora3-6.605`). Many are other people's work, carried unchanged with their authorship from Aurora Silicon, the Asahi Linux project, Omarchy, `omarchy-mlx`, and the Omarchy for Apple Silicon contributors. Thank you.

Since kernel 7.3 (local `1.703`), Aurora's 7.3 base (`da8e1acf3656`) already contains much of the earlier bring-up work under its authors' names upstream. As of `1.1691` (`c18a82f687ba`), the carried kernel series is 1,064 patches (`0001`–`1064`, adding 55 patches over `1.1661` and 22 over `1.1687` — adding T8132 deep-sleep HDMI/SD/radio/SMC pmVC/WKTP/AON PMGR/actuator gating, TEO tick-wakeup fix, PSI timer-wheel bucket alignment, G16 idle resnap cancel, D411 shared internal DCP map, DCP idle swap timing and `hdmi_idle_pcon_off=1`, ProRes zero-copy circular-ring pipelining, `sched/fair` asymmetric unstacking and tunable `misfit_rotate_mult`, and `mm/page-writeback` cold upward bandwidth ramp alongside: XDR 1600 peak budgeting and calibration, ProMotion high-priority commit and BLM settle, G16 UMA pool 5 s idle shrink and immediate `g16_idle_decay`, H16 ANE cold power-cycle fix and pool arena reclaim, T8132 HDMI/ATC2/storage PMGR auto-PM, `sched/fair` big-group unstack + `find_new_ilb()` E-core preference + asymmetric idle unstacking, `sched/topology` single-P-LLC `sd_in_multi_llcs()` cache-aware gate, `apple-clpc` all-core window/15.5 W sustained limit/on-time idle sampling/deferrable idle timers, `apple-mcc` DRAMCFG fast mode, `cpuidle/teo` default governor, `sched/psi` power-efficient coalescing and 2 s ordered workqueue, 10 s random mixing pace, APCIe auto-PM / Wi-Fi BAR0 deep-sleep resume SError fix, and `apple-pmp-thermal` single-hop 200 ms cool slow poll, 30 s cool idle dark hold, PP1b transient debounce, and SMC key cache).

Kernel patch `0157` folds the rest of the `1.617` J604 series into one integration commit; its authors are those of the `1.617` series, which the git history of `kernel/` preserves (kernel `1.617` was added in commit `4407a2a`). With `1.800` the series moved to a newer Aurora base, and 19 patches already upstream left the series (`kernel/RENUMBER.md`); they are credited there under their authors' names.

| Author | Patches |
| --- | ---: |
| Dylan Ironside | 1109 |
| Bartosz Nitka | 33 |
| Erik Bourget | 27 |
| Ryan Murray | 25 |
| RJ Skerry-Ryan | 8 |
| Sean Dolbec | 6 |
| Diljit Singh | 6 |
| DjDeveloperr | 4 |
| Daniel Fernau | 2 |
| Naeem Malik | 2 |
| Lucas Goossen | 2 |
| Eduard Moldovan | 2 |
| AxxzyWasTaken | 2 |
| Neal Gompa | 1 |
| Jonathan Goyvaerts | 1 |
| Rolando Trevino | 1 |
| nekolyanich | 1 |
| twobip | 1 |
| Nick | 1 |

Additional credits:

- Upstream `aurora-silicon/linux` PR #3293 and upstream `apple-pmp-thermal` 100 ms unbound slow-poll / SMC key-cache work (Aurora Silicon contributors), synced into kernel `1.1684` (`1033`, `1034`).
- `packages/omarchy-mlx/`: built on Joshua Warren's [omarchy-mlx](https://github.com/joshuaswarren/omarchy-mlx) (`v0.7.55`), with our G16G decode defaults merged upstream in [joshuaswarren/omarchy-mlx#1448](https://github.com/joshuaswarren/omarchy-mlx/pull/1448).
- Built-in panel defaults (`omarchy-settings-dev/patches/disp-0201`) follow `omacom/omarchy#10549` by `j-c-m`, which set `cm = "dp3"` for the Dell XPS OLED panel.
- `libfprint-git/patches/aurora-touchid-v5.patch` carried patches 0004 and 0005 from `aurora-silicon/aurora-sep-userspace` (now in the official `omacom/omarchy-pkgs` package since 2026-11-24).
- `libva-v4l2_request-avd/patches/recipe-aurora-alias.patch` carried Ryan Murray's `aurora_drv_video.so` alias (`aurora-silicon/alarm-aurora aedcf240ca91`, also proposed as `omacom/omarchy-pkgs#2375` by `edimoldovan`, now in the official package since pkgrel 2).
- `packages/aurora-audio/` uses the upstream J314/J504 speaker FIRs from `aurora-silicon/asahi-audio` (The Asahi Linux Contributors / Aurora Silicon); J604 speakers/protection also landed in official `omacom/omarchy-pkgs#4281` (Marcelo Alcantara, merged 2026-12-02).
- `packages/pipewire/` patches upstream PipeWire (`1.6.11`, Wim Taymans and PipeWire contributors).
