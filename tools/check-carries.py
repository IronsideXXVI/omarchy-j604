#!/usr/bin/env python3
"""
J604 Carry & Regression Gate (zero external dependencies, Python 3.11+ tomllib).

Verifies that no kernel .config flag, DeviceTree property, kernel module
parameter, hardware node, or [j604] package carry listed in CARRIES.toml has
been silently dropped or regressed.

Usage:
  python3 tools/check-carries.py --live
  python3 tools/check-carries.py --config /path/to/kernel/.config
"""

import argparse
import glob
import gzip
import os
import re
import shutil
import subprocess
import sys
import tomllib
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_MANIFEST = REPO_ROOT / "CARRIES.toml"


class Reporter:
    def __init__(self) -> None:
        self.passed = 0
        self.failed = 0
        self.warned = 0

    def ok(self, msg: str) -> None:
        self.passed += 1
        print(f"  [PASS] {msg}")

    def fail(self, msg: str) -> None:
        self.failed += 1
        print(f"  [FAIL] {msg}")

    def warn(self, msg: str) -> None:
        self.warned += 1
        print(f"  [WARN] {msg}")


def parse_kconfig(path: Path) -> dict[str, str]:
    opener = gzip.open if path.suffix == ".gz" else open
    cfg: dict[str, str] = {}
    with opener(path, "rt", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            if "=" in line:
                k, v = line.split("=", 1)
                cfg[k.strip()] = v.strip()
    return cfg


def check_kconfig(manifest: dict, config_path: Path, rep: Reporter) -> None:
    print(f"\n== Kernel .config invariants ({config_path}) ==")
    if not config_path.exists():
        rep.fail(f"Kernel config not found: {config_path}")
        return
    cfg = parse_kconfig(config_path)
    for key, expected in manifest.get("kernel_config", {}).items():
        actual = cfg.get(key)
        if actual == expected:
            rep.ok(f"{key}={actual}")
        else:
            rep.fail(f"{key}: expected {expected!r}, got {actual!r}")


def check_live_dtb(manifest: dict, rep: Reporter) -> None:
    print("\n== DeviceTree invariants (/sys/firmware/devicetree/base) ==")
    base = Path("/sys/firmware/devicetree/base")
    if not base.exists():
        rep.fail("DeviceTree sysfs not found (/sys/firmware/devicetree/base)")
        return
    for item in manifest.get("dtb", []):
        rel = item["path"]
        why = item.get("why", "")
        full = base / rel
        if not full.exists():
            rep.fail(f"DTB missing {rel} ({why})")
            continue
        data = full.read_bytes()
        if "expect_hex" in item:
            got = data.hex()
            if got == item["expect_hex"].lower():
                rep.ok(f"DTB {rel} == 0x{got}")
            else:
                rep.fail(f"DTB {rel}: expected 0x{item['expect_hex']}, got 0x{got} ({why})")
        elif "expect_str" in item:
            got = data.rstrip(b"\x00").decode("utf-8", errors="replace")
            if got == item["expect_str"]:
                rep.ok(f"DTB {rel} == {got!r}")
            else:
                rep.fail(f"DTB {rel}: expected {item['expect_str']!r}, got {got!r} ({why})")
        else:
            rep.ok(f"DTB {rel} exists")


def check_live_module_params(manifest: dict, rep: Reporter) -> None:
    print("\n== Kernel module parameter invariants (/sys/module) ==")
    for mod, params in manifest.get("module_params", {}).items():
        mod_dir = Path("/sys/module") / mod / "parameters"
        if not mod_dir.exists():
            rep.fail(f"Module {mod} not loaded or has no parameters dir")
            continue
        for param, expected in params.items():
            pfile = mod_dir / param
            if not pfile.exists():
                rep.fail(f"{mod}.{param}: parameter missing (carry dropped?)")
                continue
            try:
                actual = pfile.read_text(encoding="utf-8", errors="replace").strip()
            except PermissionError:
                rep.warn(f"{mod}.{param}: unreadable without root")
                continue
            if actual == str(expected):
                rep.ok(f"{mod}.{param} = {actual}")
            else:
                rep.fail(f"{mod}.{param}: expected {expected!r}, got {actual!r}")


def check_live_runtime(manifest: dict, rep: Reporter) -> None:
    print("\n== Live runtime & hardware invariants ==")
    rt = manifest.get("runtime", {})

    # mem_sleep active mode
    expected_sleep = rt.get("mem_sleep_active")
    if expected_sleep:
        ms = Path("/sys/power/mem_sleep")
        if ms.exists():
            content = ms.read_text().strip()
            if f"[{expected_sleep}]" in content:
                rep.ok(f"mem_sleep active = [{expected_sleep}]")
            else:
                rep.fail(f"mem_sleep expected [{expected_sleep}], got {content!r}")
        else:
            rep.fail("/sys/power/mem_sleep not found")

    # Required device nodes
    for dev in rt.get("required_devices", []):
        if os.path.exists(dev):
            rep.ok(f"device present: {dev}")
        else:
            rep.fail(f"device missing: {dev}")

    # Required IIO sensors
    found_iio = set()
    for nf in glob.glob("/sys/bus/iio/devices/iio:device*/name"):
        try:
            found_iio.add(Path(nf).read_text().strip())
        except OSError:
            pass
    for sensor in rt.get("required_iio_sensors", []):
        if sensor in found_iio:
            rep.ok(f"IIO sensor: {sensor}")
        else:
            rep.fail(f"IIO sensor missing: {sensor}")

    # Banned modprobe params
    banned = rt.get("banned_modprobe_params", [])
    modprobe_files = glob.glob("/etc/modprobe.d/*.conf") + glob.glob("/usr/lib/modprobe.d/*.conf")
    banned_hits = []
    for mf in modprobe_files:
        try:
            txt = Path(mf).read_text(errors="replace")
        except OSError:
            continue
        for line in txt.splitlines():
            s = line.strip()
            if not s or s.startswith("#"):
                continue
            for b in banned:
                if re.search(rf"\b{re.escape(b)}\b", s):
                    banned_hits.append(f"{mf}: {b}")
    if banned_hits:
        rep.fail(f"Banned modprobe params found: {', '.join(banned_hits)}")
    else:
        rep.ok(f"Zero banned modprobe params ({', '.join(banned)})")

    # ESP usage check
    if os.path.ismount("/boot/efi"):
        usage = shutil.disk_usage("/boot/efi")
        pct = (usage.used / usage.total) * 100.0 if usage.total else 0.0
        if pct < 85.0:
            rep.ok(f"/boot/efi usage = {pct:.1f}%")
        else:
            rep.warn(f"/boot/efi usage high: {pct:.1f}% (>=85%)")


def check_live_packages(manifest: dict, rep: Reporter) -> None:
    print("\n== [j604] installed package carries ==")
    repo_name = manifest.get("meta", {}).get("pacman_repo", "j604")
    proc = subprocess.run(
        ["pacman", "-Sl", repo_name],
        capture_output=True,
        text=True,
        check=False,
    )
    if proc.returncode != 0:
        rep.fail(f"pacman -Sl {repo_name} failed: {proc.stderr.strip()}")
        return

    installed: dict[str, str] = {}
    for line in proc.stdout.splitlines():
        parts = line.split()
        if len(parts) >= 4 and parts[3].startswith("[installed"):
            installed[parts[1]] = parts[2]

    expected_pkgs = [p for p in manifest.get("packages", []) if p.get("status", "carried") != "dropped"]
    expected_names = {p["name"] for p in expected_pkgs}

    for p in expected_pkgs:
        name = p["name"]
        ver = installed.get(name)
        if not ver:
            rep.fail(f"Package {name} NOT installed from [{repo_name}] ({p.get('why', '')})")
        else:
            rep.ok(f"{name} {ver}")

    extra = sorted(set(installed) - expected_names)
    if extra:
        rep.warn(f"Extra installed [{repo_name}] packages not listed in CARRIES.toml: {', '.join(extra)}")


def main() -> int:
    ap = argparse.ArgumentParser(description="Verify J604 carries against CARRIES.toml")
    ap.add_argument("--manifest", type=Path, default=DEFAULT_MANIFEST, help="Path to CARRIES.toml")
    ap.add_argument("--live", action="store_true", help="Run full live checks against this J604 host")
    ap.add_argument("--config", type=Path, help="Check a candidate kernel .config (or .config.gz) file")
    args = ap.parse_args()

    if not args.live and not args.config:
        args.live = True

    with open(args.manifest, "rb") as fh:
        manifest = tomllib.load(fh)

    meta = manifest.get("meta", {})
    print(f"J604 Carry Gate — {meta.get('board')} ({meta.get('model')}/{meta.get('soc')}) baseline {meta.get('baseline_kernel')}")
    rep = Reporter()

    if args.config:
        check_kconfig(manifest, args.config, rep)

    if args.live:
        check_kconfig(manifest, Path("/proc/config.gz"), rep)
        check_live_dtb(manifest, rep)
        check_live_module_params(manifest, rep)
        check_live_runtime(manifest, rep)
        check_live_packages(manifest, rep)

    print(f"\nSummary: {rep.passed} PASS, {rep.warned} WARN, {rep.failed} FAIL")
    return 1 if rep.failed else 0


if __name__ == "__main__":
    sys.exit(main())
