# J604 Port History & Native Transition Notes

This document bridges the initial bring-up phase (run remotely from Dylan's Mac Mini in `k608` / Antigravity conversation `345c9602-06c1-4964-82b5-ac9246bf38b4`) to **native daily-driver maintenance directly on J604 (`dylans-omarchybook-pro-m4`)**.

## Where We Stand (2026-12-15)
- **Parity milestone completed (2026-12-08)**: 65/65 rows DONE (100.0% parity score across all 62 measured rows on `linux-aurora 1.1717` + `mesa-aurora 1.8327` over `macOS 27.2.1 / 26B131`).
- **Current live daily-driver baseline (2026-12-15)**:
  - Kernel: `linux-aurora 7.3.0.aurora11-1.1735` (+ `headers`, + `v4l2loopback`)
  - Config/Camera: `omarchy-j604-config 1.0.0-20` (`j604-camerad` rectilinear 3040x2880 + hardware Apple AVE MCTF denoiser `/dev/video19` + Desk View auto-tilt via `aop-sensors-las`)
  - GPU/Display: `mesa-aurora`/`vulkan-aurora 1.8329` + atomic 10-bit PQ XDR stack (`aquamarine 0.16.0-1.7604`, `hyprland 0.57.2-18.604`, `omarchy-hyprland-titlebars 0.7.4-7.604`)
  - Repo: 32 GPG-signed packages served via `[j604]` (`https://github.com/IronsideXXVI/omarchy-j604/releases/download/j604-aarch64`), configured in `/etc/pacman.d/j604.conf`.
- **Active upstream PRs (~52 open)** across 7 upstream repos:
  - `aurora-silicon/linux`, `aurora-silicon/aura`, `aurora-silicon/mesa`
  - `omacom/omarchy-mac-pkgs`, `omacom/omarchy`, `omacom/omarchy-pkgs`, `omacom/libva-v4l2_request`
  - Goal: land upstream PRs and delete each corresponding `[j604]` carry once merged.

## Why We Moved Off the Mac Mini
1. **Context rot**: A single 16,179-step conversation + 41 stale bring-up Markdown files + 2.4 MB `LEAD-STATE.md` caused agents to lose track of live state and re-introduce old bring-up assumptions.
2. **Dropped carries on kernel rebases**: Without a machine-checked manifest, rebasing onto `aurora11` (`k1717 -> k1725`) silently dropped 11+ P0/P1 carries. `CARRIES.toml` + `tools/check-carries.py` now enforces every carry before ship.
3. **Native debugging**: Running directly on J604 lets agents inspect live `/proc/config.gz`, `/sys/firmware/devicetree/base`, `/sys/module/*`, `journalctl`, camera/display/sleep behavior, and build native `aarch64` packages without remote SSH gymnastics.

## Cold Archives (Mac Mini, Optional)
If historical bring-up logs, old kernel stages, or Nov/Dec test artifacts are ever needed, they remain archived on `mac-mini` (Tailscale SSH `ssh mac-mini`):
- Bring-up workspace: `/Users/ironsidexxvi/Projects/OmarchyJ604/tools-parent/install-day/k608` (43 GB)
- Build sparsebundle & `ws-linux.git`: `/Volumes/j604build`
- GPG key backup: `/Users/ironsidexxvi/Projects/J604PrivateBackup/j604-repo-gnupg`
- Legacy Mac Mini `launchd` jobs (can be unloaded once fully retired):
  `com.dylan.j604-dashboard`, `com.j604.tracker`, `com.ironside.j604-stallalarm`, `com.ironside.j604-git48`, `com.ironside.j604-heal-watch`.
