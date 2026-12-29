# J604 (T8132 / Mac16,1) Hardware Footguns & Standing Safety Rules

Hard-won lessons from J604 bring-up. Read before touching kernel drivers, DTB, display, sleep, thermal, or boot/ESP files.

## 1. Instant Hardware Faults / Resets (NEVER DO)
- **Never AP-read forbidden T8132 MMIO ranges**: Reading `a0dcs0` 2nd 16 KiB page (`0x220404050`/`0x220404060`), `disp-0` (`0x308080000`), or `DISP_SPI..HILO` (`0x380710008..0x380710060`) triggers an instant SError hardware reset.
- **Never toggle `dcal_props` `145=0`, `147=0`, or `150=1`** at boot or runtime on T8132: trips `apple-pmp-thermal: sensor error -19` (`-ENODEV`).
- **Never drop `PMC boost_enable` (`DISP_VMIN` 360 MHz) while the internal panel is lit**: `3024x1964 @ 120 Hz` active scanout requires `533 MHz` (`DISP_VNOM_NOEXT`, `PMC DVMR = 0x1`) with `PWR028 = 80%` OFF. Dropping to 360 MHz causes scanout FIFO underflow (bottom ~88% dark gray) and breaks `DISP_PPP` VBLANK power-gating.
- **Never bundle untested `apple-pmp-thermal.c` changes** into a release kernel without verifying zero `PMPEV` / `-61` sensor errors under load and idle.
- **Keep `iomfb_m4_panel_edr_capable(dcp)` in `dcp_edr_live()` (`iomfb.c`, patch `0083`)**: `dcp_crtc_atomic_check()` checks M4 EDR capability, but upstream `dcp_edr_live()` only checked `dcp_panel_edr_supported(dcp)` (which returns `false` on M4). Leaving M4 out forces `crtc_state->mode_changed = true` on `Colorspace`/`HDR_OUTPUT_METADATA` commits (such as `AQ_SPLASH_ADOPT=1` Hyprland handoff or dynamic `max_cll`), pulling the still-bound 8-bit sRGB splash plane into a PQ BT.2020 presentation and causing a ~60–80 ms electric-green flash.
- **Do not copy `m1n1`'s `simple-framebuffer` back during `iomfb_m4_activate()`**: `dcp_m4_pmp_get()` blanks the panel to black (~220 ms) before `iomfb_m4_activate()` finishes; re-presenting `m1n1`'s logo briefly right before the boot splash opens `card1` creates a visible double-blink. Rely on `CONFIG_FRAMEBUFFER_CONSOLE_DEFERRED_TAKEOVER=y` instead so `fbcon` stays quiet until userspace takes over `card1`.

## 2. Kernel Rebase & Carry Retention Rules
- **Never rebase `linux-aurora` without running `tools/check-carries.py`**: The `k1717 -> k1725` rebase onto `aurora11` silently dropped 11+ P0/P1 carries (`CONFIG_TRANSPARENT_HUGEPAGE`/`ARM64_CONTPTE`, `idle_swap_timestamps`, `int_async_flip`, HDMI-A PS190 power-off, `t8132_irq_cluster=0`, `misfit_unstack`, USB Gen2, AVE 8K, ProRes init rows, SMC `sleep-pmvc` DTB). Every required carry lives in `CARRIES.toml`.
- **Keep `linux-aurora-next` (or Limine fallback) intact when testing kernels**: Never overwrite your only bootable kernel slot with an untested build.
- **No banned modprobe params**: Never ship `show_notch`, `xart_writes`, or `provision_keybag` in `/etc/modprobe.d/`.

## 3. Packaging, Boot & Userland Safety Rules
- **Atomic XDR stack**: `aquamarine`, `hyprland`, and `omarchy-hyprland-titlebars` share ABI—always rebuild and ship all three together.
- **Never ship executable (`+x`) systemd unit files** or drop-ins, and never ship `.pyc` / `__pycache__` bloat inside Python packages (`tools/audit-j604-drift.py` enforces both).
- **Preserve daemon restarts in `omarchy-j604-config.install`**: `post_upgrade` must restart `omarchy-mac-truetone`, `j604-camerad`, and `omarchy-mac-powerprofiles-floor`.
- **ESP / Limine hygiene**: Always `sync` after updating `/boot/efi/limine.conf` or kernels, and keep `/boot/efi` usage comfortably below 80%.
- **Never re-enable auto-login** or alter user authentication/LUKS prompts without explicit request.
- **Keep `main` as the public release branch**: `j604-setup.sh` and `j604-verify.sh` are curled directly from `raw.githubusercontent.com/IronsideXXVI/omarchy-j604/main/...`. Do active work on feature branches -> `dev` -> PR to `main`.
