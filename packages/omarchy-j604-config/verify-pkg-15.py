#!/usr/bin/env python3
"""Offline verification suite for omarchy-j604-config 1.0.0-15."""

import hashlib
import json
import os
import stat
import subprocess
import sys
import tempfile
from pathlib import Path

PKG_14 = Path("/pkg14/omarchy-j604-config-1.0.0-14-aarch64.pkg.tar.zst")
PKG_15 = Path("/pkg15/omarchy-j604-config-1.0.0-15-aarch64.pkg.tar.zst")

EXPECTED_POINTER = [
    0, 0.04425, 0.10053, 0.19062, 0.28687, 0.39515, 0.51815, 0.65609,
    0.80915, 0.97743, 1.161, 1.3598, 1.574, 1.8035, 2.0482, 2.3082,
    2.5833, 2.8736, 3.179, 3.4993, 3.8344, 4.1838, 4.547, 4.9234,
    5.3124, 5.7132, 6.1251, 6.5475, 6.9798, 7.4211, 7.8708, 8.3283,
    8.7928, 9.2636, 9.7401, 10.222, 10.707, 11.197, 11.689, 12.183,
    12.679, 13.176, 13.673, 14.169, 14.664, 15.157, 15.648, 16.135,
    16.618, 17.096, 17.569, 18.036, 18.495, 18.948, 19.392, 19.827,
    20.252, 20.668, 21.072, 21.464, 21.844, 22.211, 22.564, 22.903,
]

EXPECTED_SCROLL = [
    0, 0.076159, 0.18117, 0.30274, 0.44498, 0.60788, 0.79144, 0.99567,
    1.2206, 1.4661, 1.7323, 2.0192, 2.3267, 2.6549, 3.0038, 3.3733,
    3.7635, 4.1743, 4.6059, 5.058, 5.5309, 6.0244, 6.5385, 7.0733,
    7.6288, 8.205, 8.8017, 9.4074, 10.013, 10.619, 11.224, 11.83,
    12.436, 13.041, 13.647, 14.253, 14.858, 15.464, 16.07, 16.675,
    17.281, 17.887, 18.492, 19.098, 19.704, 20.309, 20.915, 21.521,
    22.126, 22.732, 23.335, 23.924, 24.498, 25.059, 25.609, 26.146,
    26.673, 27.189, 27.696, 28.194, 28.683, 29.164, 29.637, 30.103,
]

PASS = 0
FAIL = 0


def check(cond: bool, name: str, detail: str = "") -> None:
    global PASS, FAIL
    if cond:
        PASS += 1
        print(f"PASS: {name}")
    else:
        FAIL += 1
        print(f"FAIL: {name}" + (f" ({detail})" if detail else ""), file=sys.stderr)


def sha256(p: Path) -> str:
    return hashlib.sha256(p.read_bytes()).hexdigest()


def list_entries(pkg: Path) -> list[str]:
    r = subprocess.run(["bsdtar", "-tf", str(pkg)], capture_output=True, text=True, check=True)
    return sorted(line for line in r.stdout.splitlines() if line)


def list_files(pkg: Path) -> set[str]:
    return {e for e in list_entries(pkg) if not e.endswith("/") and not e.startswith(".")}


def file_sig(root: Path, rel: str) -> tuple:
    p = root / rel
    st = os.lstat(p)
    mode = stat.S_IMODE(st.st_mode)
    if stat.S_ISLNK(st.st_mode):
        return ("link", mode, os.readlink(p))
    return ("file", mode, sha256(p))


def interp_curve(step: float, pts: list[float], x: float) -> float:
    idx_f = x / step
    if idx_f <= 0:
        return pts[0]
    i = int(idx_f)
    if i >= len(pts) - 1:
        slope = (pts[-1] - pts[-2]) / step
        return pts[-1] + slope * (x - (len(pts) - 1) * step)
    frac = idx_f - i
    return pts[i] + frac * (pts[i + 1] - pts[i])


def main() -> int:
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        d14 = tmp / "p14"
        d15 = tmp / "p15"
        d14.mkdir()
        d15.mkdir()
        subprocess.run(["bsdtar", "-xf", str(PKG_14), "-C", str(d14)], check=True)
        subprocess.run(["bsdtar", "-xf", str(PKG_15), "-C", str(d15)], check=True)

        # 1. Exact diff vs 1.0.0-14
        e14 = set(list_entries(PKG_14))
        e15 = set(list_entries(PKG_15))
        check(
            e15 - e14 == {"usr/share/omarchy-j604/hypr/macos-trackpad.lua"} and e14 - e15 == set(),
            "bsdtar -tf diff vs 1.0.0-14 is strictly +usr/share/omarchy-j604/hypr/macos-trackpad.lua",
            f"added={sorted(e15 - e14)} removed={sorted(e14 - e15)}",
        )

        f14 = list_files(PKG_14)
        changed = [rel for rel in sorted(f14) if file_sig(d14, rel) != file_sig(d15, rel)]
        check(
            len(changed) == 0,
            f"100% of {len(f14)} existing files/symlinks/modes from 1.0.0-14 are byte-identical",
            str(changed),
        )

        check(
            sha256(d14 / ".INSTALL") == sha256(d15 / ".INSTALL"),
            ".INSTALL is byte-identical to 1.0.0-14",
        )

        lua_path = d15 / "usr/share/omarchy-j604/hypr/macos-trackpad.lua"
        mode = stat.S_IMODE(lua_path.stat().st_mode)
        check(mode == 0o644, "macos-trackpad.lua mode is 0644", oct(mode))

        pyc = [e for e in e15 if e.endswith(".pyc") or "__pycache__" in e]
        check(len(pyc) == 0, "0 .pyc or __pycache__ entries in 1.0.0-15", str(pyc))

        # 2. Lua unit tests
        r_guard = subprocess.run(
            ["/usr/bin/lua", "-e", f"hl = nil; dofile({str(lua_path)!r}); hl = {{}}; dofile({str(lua_path)!r})"],
            capture_output=True,
            text=True,
        )
        check(r_guard.returncode == 0, "macos-trackpad.lua guards cleanly when hl is nil or hl.device is nil", r_guard.stderr)

        lua_harness = f"""
local calls = {{}}
hl = {{
  device = function(tbl)
    table.insert(calls, tbl)
  end
}}
dofile({str(lua_path)!r})
assert(#calls == 1, "expected 1 hl.device call, got " .. tostring(#calls))
local c = calls[1]
io.write("NAME=" .. tostring(c.name) .. "\\n")
io.write("ACCEL=" .. tostring(c.accel_profile) .. "\\n")
io.write("SCROLL=" .. tostring(c.scroll_points) .. "\\n")
"""
        r_mock = subprocess.run(["/usr/bin/lua", "-e", lua_harness], capture_output=True, text=True)
        check(r_mock.returncode == 0, "macos-trackpad.lua executes cleanly with mock hl.device", r_mock.stderr)

        kv = dict(line.split("=", 1) for line in r_mock.stdout.splitlines() if "=" in line)
        check(kv.get("NAME") == "apple-mtp-multi-touch", "device name is apple-mtp-multi-touch", repr(kv.get("NAME")))

        accel_toks = kv.get("ACCEL", "").split()
        check(
            len(accel_toks) == 66 and accel_toks[0] == "custom" and accel_toks[1] == "1.078",
            "accel_profile starts with 'custom 1.078' + 64 points",
            f"len={len(accel_toks)} head={accel_toks[:3]}",
        )
        ptr_pts = [float(x) for x in accel_toks[2:]]
        check(ptr_pts[0] == 0.0, "pointer curve starts at 0", str(ptr_pts[0]))
        check(
            all(ptr_pts[i] <= ptr_pts[i + 1] for i in range(len(ptr_pts) - 1)),
            "pointer curve is strictly non-decreasing",
        )
        check(
            ptr_pts == EXPECTED_POINTER,
            "pointer curve matches all 64 expected values exactly",
        )

        scroll_toks = kv.get("SCROLL", "").split()
        check(
            len(scroll_toks) == 65 and scroll_toks[0] == "0.784",
            "scroll_points starts with '0.784' + 64 points",
            f"len={len(scroll_toks)} head={scroll_toks[:3]}",
        )
        scr_pts = [float(x) for x in scroll_toks[1:]]
        check(scr_pts[0] == 0.0, "scroll curve starts at 0", str(scr_pts[0]))
        check(
            all(scr_pts[i] <= scr_pts[i + 1] for i in range(len(scr_pts) - 1)),
            "scroll curve is strictly non-decreasing",
        )
        check(
            scr_pts == EXPECTED_SCROLL,
            "scroll curve matches all 64 expected values exactly",
        )

        # Verify expected pts/mm at 10, 100, 300, 500 mm/s (apple-mtp-multi-touch 98 u/mm => 0.098 u/ms per mm/s)
        ptr_expected_pts_mm = {10: 4.0227, 100: 9.9412, 300: 22.2179, 500: 30.7604}
        scr_expected_pts_mm = {10: 4.0965, 100: 9.9632, 300: 21.0227, 500: 23.8960}
        for v in (10, 100, 300, 500):
            v_u_ms = v * 0.098
            y_ptr = interp_curve(1.078, ptr_pts, v_u_ms)
            ptr_pts_mm = y_ptr * 1000.0 / v
            y_scr = interp_curve(0.784, scr_pts, v_u_ms)
            scr_pts_mm = y_scr * 0.4 * 1000.0 / v
            check(
                abs(ptr_pts_mm - ptr_expected_pts_mm[v]) < 0.005,
                f"pointer curve at {v} mm/s = {ptr_pts_mm:.4f} pts/mm (expected {ptr_expected_pts_mm[v]:.4f})",
            )
            check(
                abs(scr_pts_mm - scr_expected_pts_mm[v]) < 0.005,
                f"scroll curve at {v} mm/s = {scr_pts_mm:.4f} pts/mm (expected {scr_expected_pts_mm[v]:.4f}, pre-scaled={y_scr*1000.0/v:.4f})",
            )

    print(f"\nPKG-15 VERIFY SUMMARY: {PASS} passed, {FAIL} failed")
    return 0 if FAIL == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
