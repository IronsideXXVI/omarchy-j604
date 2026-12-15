# J604 Omarchy Port — Native Maintenance Rules

You are working **natively on Dylan's M4 MacBook Pro 14 (J604 / `Mac16,1` / `T8132`)** running Omarchy Linux. This repository (`~/Projects/omarchy-j604`) is the single source of truth for the J604 port, its `[j604]` package carries, and upstream PR tracking.

## Before Making Changes
1. Read `CARRIES.toml` (the authoritative list of kernel `.config`, DTB, module-param, device, and `[j604]` package carries + upstream PRs).
2. Read `docs/HARDWARE-FOOTGUNS.md` before touching kernel code, DTB, display, sleep, thermal, or boot/ESP configuration.
3. Run `python3 tools/check-carries.py --live` to verify current live system health before changing anything.

## Branching & Git Workflow
- **`main`** is the public release branch (`j604-setup.sh` and `j604-verify.sh` are fetched directly from `main`). Never force-push or push unreviewed changes to `main`.
- **`dev`** is the active integration branch. Do work on `feat/<name>`, `fix/<name>`, or `chore/<name>` branches off `dev`, push regularly, and open PRs (`feat -> dev`, and `dev -> main` when ready to release).
- Keep temporary upstream fork checkouts inside `.work/forks/` (gitignored) rather than cluttering `~/Projects/`.

## Zero-Regression Ship Gate (MANDATORY)
Before publishing any kernel or `[j604]` package update to GitHub Releases (`j604-aarch64`):
1. **Carry check**: Run `python3 tools/check-carries.py --config <kernel-.config>` (for kernel builds) and `python3 tools/check-carries.py --live` after installing. If any carry in `CARRIES.toml` is missing, **abort**—do not ship unless it is explicitly updated to `dropped` with the merged upstream PR reference.
2. **Package drift audit**: Run `python3 tools/audit-j604-drift.py --release-dir <dir>` to check `vercmp` ordering against upstream `[omarchy]`/`[core]`/`[extra]`/`[alarm]`, zero `.pyc` bloat, zero executable systemd units, zero banned modprobe params, and zero file collisions.
3. **Keep kernel sources in sync**: When bumping `linux-aurora`, update `CARRIES.toml` and `STATUS.md` in the same PR so repo docs never drift behind the published binary release.
4. **Live smoke & fallback**: Verify `bash j604-verify.sh` and keep a working Limine fallback boot entry before testing an unproven kernel.
5. **Signing**: Sign `[j604]` packages with the local `[j604]` GPG key (`E2AA6E088A9B78BC` in `~/.gnupg`, never committed to Git).

## Upstream PR Hygiene
- Run `bash tools/pr-watch.sh` to check all open PRs across `aurora-silicon/*` and `omacom/*`, spot CI failures or review feedback, and identify merged PRs whose local carry in `CARRIES.toml` can now be dropped.
- Carry cleanly when needed, upstream every generalizable fix, and drop carries as soon as upstream merges and ships them.

## Keep Chats Short & Repo-Backed
- Do not let project state live only in chat history. Record durable decisions, new carries, and hardware lessons in `CARRIES.toml`, `docs/HARDWARE-FOOTGUNS.md`, and `STATUS.md` so every fresh conversation starts sharp with zero context rot.
