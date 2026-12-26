#!/usr/bin/env python3
"""
Pre-publish drift and regression audit for the [j604] Arch/Omarchy repository.

Checks every .pkg.tar.* archive in a release directory for:
  1. vercmp ordering against upstream [omarchy], [core], [extra], and [alarm]
     databases (flags stale bases, shadowed upstream releases, equal versions,
     and pkgrels that overshoot the next upstream integer release).
  2. __pycache__ / .pyc bloat inside Python packages (FAIL on venv/bloat,
     WARN on system site-packages bytecode; --strict-pycache turns WARN to FAIL).
  3. Executable (+x / 0755) systemd unit files or drop-ins under
     usr/lib/systemd/{system,user} and etc/systemd/{system,user}.
  4. Stale kernel module parameters in modprobe.d
     (show_notch, xart_writes, provision_keybag).
  5. Intra-repository cross-package file collisions inside [j604].
  6. omarchy-j604-config .INSTALL post_upgrade daemon restarts
     (omarchy-mac-truetone, j604-camerad, omarchy-mac-powerprofiles-floor).

Exit code: 0 if zero FAILs, 1 if any FAILs are detected.
"""

import argparse
import collections
import glob
import io
import os
import re
import subprocess
import sys
import tarfile
import urllib.request

REPO_ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_RELEASE_DIR = os.path.join(REPO_ROOT, ".work", "j604-release")
DEFAULT_DBS_DIR = os.path.join(REPO_ROOT, ".work", "audit-dbs")

BANNED_MODPROBE_PARAMS = (
    "show_notch",
    "xart_writes",
    "provision_keybag",
)

REQUIRED_CONFIG_RESTARTS = (
    "omarchy-mac-truetone",
    "j604-camerad",
    "omarchy-mac-powerprofiles-floor",
)

SYSTEMD_UNIT_RE = re.compile(
    r"^(?:usr/lib|etc)/systemd/(?:system|user)/.*"
    r"(?:\.(?:service|path|timer|socket|target|mount|automount|swap|slice|scope)|\.d/[^/]+\.conf)$"
)

METADATA_FILES = {
    ".PKGINFO",
    ".BUILDINFO",
    ".MTREE",
    ".INSTALL",
    ".CHANGELOG",
}

LIVE_DB_URLS = {
    "omarchy-stable.db": "https://pkgs.omarchy.org/stable/aarch64/omarchy.db",
    "omarchy-edge.db": "https://pkgs.omarchy.org/edge/aarch64/omarchy.db",
    "alarm-stable-core.db": "https://arm-stable-mirror.omarchy.org/aarch64/core/core.db",
    "alarm-stable-extra.db": "https://arm-stable-mirror.omarchy.org/aarch64/extra/extra.db",
    "alarm-stable-alarm.db": "https://arm-stable-mirror.omarchy.org/aarch64/alarm/alarm.db",
}


# ---------------------------------------------------------------------------
# Pure-Python exact libalpm alpm_pkg_vercmp implementation
# ---------------------------------------------------------------------------

def _split_evr(ver: str):
    """Split [epoch:]version[-release] into (epoch, version, release)."""
    epoch = "0"
    rest = ver
    if ":" in rest:
        e, after = rest.split(":", 1)
        if e.isdigit():
            epoch = e
            rest = after
    if "-" in rest:
        version, release = rest.rsplit("-", 1)
    else:
        version, release = rest, None
    return epoch, version, release


def _rpmvercmp(a: str, b: str) -> int:
    """Exact port of libalpm rpmvercmp()."""
    if a == b:
        return 0

    i = 0
    j = 0
    la = len(a)
    lb = len(b)

    while i < la and j < lb:
        # Skip non-alphanumeric separators, tracking length
        si = i
        while i < la and not a[i].isalnum():
            i += 1
        sj = j
        while j < lb and not b[j].isalnum():
            j += 1

        if (i - si) != (j - sj):
            return 1 if (i - si) > (j - sj) else -1

        if i >= la or j >= lb:
            break

        # Grab next all-digit or all-alpha segment
        if a[i].isdigit():
            sa = i
            while i < la and a[i].isdigit():
                i += 1
            sb = j
            while j < lb and b[j].isdigit():
                j += 1
            isnum = True
        else:
            sa = i
            while i < la and a[i].isalpha():
                i += 1
            sb = j
            while j < lb and b[j].isalpha():
                j += 1
            isnum = False

        # One side ran out of matching type
        if sa == i:
            return -1
        if sb == j:
            return 1 if isnum else -1

        seg_a = a[sa:i]
        seg_b = b[sb:j]

        if isnum:
            seg_a = seg_a.lstrip("0")
            seg_b = seg_b.lstrip("0")
            if len(seg_a) != len(seg_b):
                return 1 if len(seg_a) > len(seg_b) else -1

        if seg_a != seg_b:
            return 1 if seg_a > seg_b else -1

    if i == la and j == lb:
        return 0

    # Trailing non-alnum beats end-of-string; alpha loses to end-of-string (e.g. 1.0a < 1.0)
    if (i == la and not b[j].isalpha()) or (i < la and a[i].isalpha()):
        return -1
    return 1


def vercmp(a: str, b: str) -> int:
    """Exact port of libalpm alpm_pkg_vercmp()."""
    if a == b:
        return 0
    e1, v1, r1 = _split_evr(a)
    e2, v2, r2 = _split_evr(b)

    ret = _rpmvercmp(e1, e2)
    if ret != 0:
        return ret
    ret = _rpmvercmp(v1, v2)
    if ret != 0:
        return ret
    if r1 is not None and r2 is not None:
        return _rpmvercmp(r1, r2)
    return 0


def leading_pkgrel_int(rel: str):
    m = re.match(r"^(\d+)", rel or "")
    return int(m.group(1)) if m else None


# ---------------------------------------------------------------------------
# Archive & DB readers
# ---------------------------------------------------------------------------

def open_tar_auto(path: str):
    real_path = os.path.realpath(path)
    with open(real_path, "rb") as fh:
        magic = fh.read(4)
    if magic == b"\x28\xb5\x2f\xfd":
        proc = subprocess.run(["zstd", "-dc", real_path], capture_output=True, check=True)
        return tarfile.open(fileobj=io.BytesIO(proc.stdout), mode="r:")
    return tarfile.open(real_path, mode="r:*")


def load_sync_db(path: str) -> dict:
    """Return {pkgname: version} from a pacman .db archive."""
    if not os.path.isfile(path):
        return {}
    tf = open_tar_auto(path)
    out = {}
    try:
        for m in tf.getmembers():
            if not m.name.endswith("/desc"):
                continue
            fobj = tf.extractfile(m)
            if not fobj:
                continue
            lines = fobj.read().decode("utf-8", errors="replace").splitlines()
            name = None
            ver = None
            for idx, line in enumerate(lines):
                if line == "%NAME%" and idx + 1 < len(lines):
                    name = lines[idx + 1].strip()
                elif line == "%VERSION%" and idx + 1 < len(lines):
                    ver = lines[idx + 1].strip()
            if name and ver:
                out[name] = ver
    finally:
        tf.close()
    return out


def refresh_upstream_dbs(dbs_dir: str):
    os.makedirs(dbs_dir, exist_ok=True)
    for fname, url in LIVE_DB_URLS.items():
        dst = os.path.join(dbs_dir, fname)
        tmp = dst + ".tmp"
        req = urllib.request.Request(url, headers={"User-Agent": "j604-drift-audit/1"})
        with urllib.request.urlopen(req, timeout=30) as resp, open(tmp, "wb") as out:
            out.write(resp.read())
        os.replace(tmp, dst)


def parse_pkginfo_bytes(raw: bytes) -> dict:
    info = {}
    for line in raw.decode("utf-8", errors="replace").splitlines():
        if "=" in line and not line.startswith("#"):
            k, v = line.split("=", 1)
            info.setdefault(k.strip(), []).append(v.strip())
    return info


def normalize_tar_name(raw_name: str) -> str:
    name = raw_name
    while name.startswith("./"):
        name = name[2:]
    return name.lstrip("/")


def list_pkg_archives(directory: str):
    paths = []
    for p in sorted(glob.glob(os.path.join(directory, "*.pkg.tar.*"))):
        if p.endswith(".sig") or not os.path.isfile(p):
            continue
        paths.append(p)
    return paths


# ---------------------------------------------------------------------------
# Checks
# ---------------------------------------------------------------------------

def check_config_install_restarts(install_text: str):
    """Verify post_upgrade restarts required active J604 daemons."""
    missing = []
    if not install_text:
        return list(REQUIRED_CONFIG_RESTARTS), "missing .INSTALL scriptlet"

    has_post_upgrade = bool(re.search(r"^\s*post_upgrade\s*\(\)", install_text, re.M))
    if not has_post_upgrade:
        return list(REQUIRED_CONFIG_RESTARTS), "missing post_upgrade() function"

    # Strip comments so commented-out lines do not satisfy the check
    active_lines = []
    for line in install_text.splitlines():
        stripped = line.strip()
        if stripped.startswith("#"):
            continue
        active_lines.append(line)
    active_code = "\n".join(active_lines)

    for daemon in REQUIRED_CONFIG_RESTARTS:
        pat = re.compile(
            r"\bsystemctl\b[^\n;]*\b(?:try-restart|restart|reload-or-restart|try-reload-or-restart)\b[^\n;]*"
            + re.escape(daemon)
        )
        if not pat.search(active_code):
            missing.append(daemon)
    return missing, None


def audit_directory(release_dir: str, dbs_dir: str, strict_pycache: bool = False, extra_pkg_dirs=None):
    fails = []
    warns = []
    passes = []

    def fail(code, msg):
        fails.append((code, msg))

    def warn(code, msg):
        warns.append((code, msg))

    def ok(msg):
        passes.append(msg)

    # Load upstream DBs
    upstream_channels = {}
    channel_specs = [
        ("omarchy-stable", ["omarchy-stable.db"]),
        ("omarchy-edge", ["omarchy-edge.db"]),
        ("alarm-core", ["alarm-stable-core.db", "alarm-edge-core.db"]),
        ("alarm-extra", ["alarm-stable-extra.db", "alarm-edge-extra.db"]),
        ("alarm-alarm", ["alarm-stable-alarm.db", "alarm-edge-alarm.db"]),
    ]
    loaded_dbs = 0
    for cname, filenames in channel_specs:
        merged = {}
        for fn in filenames:
            p = os.path.join(dbs_dir, fn)
            if os.path.isfile(p):
                data = load_sync_db(p)
                loaded_dbs += 1
                for k, v in data.items():
                    if k not in merged or vercmp(v, merged[k]) > 0:
                        merged[k] = v
        upstream_channels[cname] = merged

    if loaded_dbs == 0:
        warn("NO_UPSTREAM_DBS", f"No upstream .db files found in {dbs_dir}; vercmp checks skipped")

    pkgs = list_pkg_archives(release_dir)
    if not pkgs:
        fail("NO_PACKAGES", f"No .pkg.tar.* archives found in {release_dir}")
        return passes, warns, fails

    file_owners = collections.defaultdict(list)
    seen_pkgnames = {}
    config_install_found = False

    # Scan all packages in release_dir
    for pkg_path in pkgs:
        fname = os.path.basename(pkg_path)
        tf = open_tar_auto(pkg_path)
        pkgname = fname
        pkgver = ""
        install_text = None
        pycache_venv = 0
        pycache_other = 0
        exec_units = []
        stale_modprobe = []

        try:
            for m in tf.getmembers():
                name = normalize_tar_name(m.name)
                if name == ".PKGINFO" and m.isfile():
                    raw = tf.extractfile(m).read()
                    pinfo = parse_pkginfo_bytes(raw)
                    pkgname = pinfo.get("pkgname", [fname])[0]
                    pkgver = pinfo.get("pkgver", [""])[0]
                    continue
                if name == ".INSTALL" and m.isfile():
                    install_text = tf.extractfile(m).read().decode("utf-8", errors="replace")
                    continue

                if name in METADATA_FILES or name.startswith("."):
                    continue

                if not m.isdir():
                    file_owners[name].append(f"{pkgname} ({fname})")

                # Check 2: __pycache__ / .pyc bloat
                if "__pycache__" in name.split("/") or name.endswith((".pyc", ".pyo")):
                    if "/venv/" in f"/{name}" or "omarchy-mlx" in name:
                        pycache_venv += 1
                    else:
                        pycache_other += 1

                # Check 3: Executable systemd unit files
                if m.isfile() and SYSTEMD_UNIT_RE.match(name):
                    if (m.mode & 0o111) != 0:
                        exec_units.append((name, oct(m.mode & 0o7777)))

                # Check 4: Stale modprobe.d params
                if m.isfile() and (
                    name.startswith("usr/lib/modprobe.d/") or name.startswith("etc/modprobe.d/")
                ):
                    txt = tf.extractfile(m).read().decode("utf-8", errors="replace")
                    for lineno, line in enumerate(txt.splitlines(), 1):
                        code = line.split("#", 1)[0].strip()
                        if not code:
                            continue
                        for bad in BANNED_MODPROBE_PARAMS:
                            if re.search(rf"\b{re.escape(bad)}\b", code):
                                stale_modprobe.append((name, lineno, bad, code))
        finally:
            tf.close()

        if pkgname in seen_pkgnames:
            fail(
                "DUPLICATE_PKGNAME",
                f"{pkgname}: multiple archives in release dir ({seen_pkgnames[pkgname]} and {fname})",
            )
        seen_pkgnames[pkgname] = fname

        # Report Check 2
        if pycache_venv > 0:
            fail(
                "PYCACHE_VENV_BLOAT",
                f"{pkgname} ({pkgver}): {pycache_venv} __pycache__/.pyc entries in venv (causes pacman file conflicts)",
            )
        if pycache_other > 0:
            msg = f"{pkgname} ({pkgver}): {pycache_other} __pycache__/.pyc entries in package archive"
            if strict_pycache or pycache_other >= 50:
                fail("PYCACHE_BLOAT", msg)
            else:
                warn("PYCACHE_SITE_PACKAGES", msg)

        # Report Check 3
        for unit_path, mode_str in exec_units:
            fail("EXEC_SYSTEMD_UNIT", f"{pkgname} ({pkgver}): executable systemd unit {unit_path} (mode {mode_str}, expected 0644)")

        # Report Check 4
        for mp_path, lineno, bad, code in stale_modprobe:
            fail("STALE_MODPROBE_PARAM", f"{pkgname} ({pkgver}): stale param '{bad}' in {mp_path}:{lineno} -> {code}")

        # Report Check 6 (omarchy-j604-config .INSTALL)
        if pkgname == "omarchy-j604-config":
            config_install_found = True
            missing_daemons, err_reason = check_config_install_restarts(install_text)
            if err_reason:
                fail("CONFIG_INSTALL_MISSING", f"{pkgname} ({pkgver}): {err_reason}")
            elif missing_daemons:
                fail(
                    "CONFIG_INSTALL_NO_RESTART",
                    f"{pkgname} ({pkgver}): .INSTALL post_upgrade does not restart active daemon(s): {', '.join(missing_daemons)}",
                )
            else:
                ok(f"{pkgname} ({pkgver}): .INSTALL post_upgrade restarts all required daemons")

        # Report Check 1: vercmp against upstream DBs
        if loaded_dbs > 0 and pkgver:
            j_epoch, j_ver, j_rel = _split_evr(pkgver)
            j_ev = f"{j_epoch}:{j_ver}" if j_epoch != "0" else j_ver

            up_matches = []
            for cname, db_map in upstream_channels.items():
                if pkgname in db_map:
                    up_matches.append((cname, db_map[pkgname]))

            if up_matches:
                # Highest upstream version across stable/edge/extra/alarm
                max_cname, max_up_ver = up_matches[0]
                for cname, uver in up_matches[1:]:
                    if vercmp(uver, max_up_ver) > 0:
                        max_cname, max_up_ver = cname, uver

                # Check against every channel where upstream exists
                # 1) Never sort strictly below upstream (shadows newer upstream!)
                shadowed = []
                for cname, uver in up_matches:
                    cmp_val = vercmp(pkgver, uver)
                    if cmp_val < 0:
                        shadowed.append((cname, uver))
                    elif cmp_val == 0:
                        fail(
                            "VERCMP_EQUAL_UPSTREAM",
                            f"{pkgname}: j604={pkgver} == {cname}={uver} (missing carry suffix or drop redundant carry)",
                        )
                if shadowed:
                    details = ", ".join(f"{c}={v}" for c, v in shadowed)
                    fail(
                        "VERCMP_SHADOWS_UPSTREAM",
                        f"{pkgname}: j604={pkgver} < upstream ({details}) — [j604] priority would pin/downgrade users!",
                    )

                # 2) If same epoch:pkgver as highest upstream, verify j604 sorts cleanly in (up, next_int)
                u_epoch, u_ver, u_rel = _split_evr(max_up_ver)
                u_ev = f"{u_epoch}:{u_ver}" if u_epoch != "0" else u_ver
                if vercmp(j_ev, u_ev) == 0:
                    u_maj = leading_pkgrel_int(u_rel)
                    j_maj = leading_pkgrel_int(j_rel)
                    if u_maj is not None and j_maj is not None:
                        next_up_int = f"{u_ev}-{u_maj + 1}"
                        if vercmp(pkgver, next_up_int) >= 0:
                            # Allow +1 if intentionally ahead of cached stable/edge (warn), FAIL if >= +2
                            if j_maj >= u_maj + 2:
                                fail(
                                    "VERCMP_OVERSHOOTS_UPSTREAM",
                                    f"{pkgname}: j604={pkgver} >= {next_up_int} (highest upstream {max_cname}={max_up_ver})",
                                )
                            else:
                                warn(
                                    "VERCMP_AHEAD_OF_UPSTREAM_REL",
                                    f"{pkgname}: j604={pkgver} >= {next_up_int} (highest upstream {max_cname}={max_up_ver}; verify upstream PR/release alignment)",
                                )
                # 3) Catch dangerous multi-dot pkgrels like 1.2.604 (sorts < 1.604!)
                if j_rel and j_rel.count(".") >= 2:
                    warn(
                        "VERCMP_MULTIDOT_PKGREL",
                        f"{pkgname}: pkgrel '{j_rel}' has >=2 dots; verify vercmp against prior .604 carries",
                    )

    # Check 5: Cross-package file collisions inside [j604]
    collisions = {p: owners for p, owners in file_owners.items() if len(owners) > 1}
    if collisions:
        for path, owners in sorted(collisions.items()):
            fail("INTRA_REPO_COLLISION", f"File collision on '{path}': {', '.join(owners)}")
    else:
        ok(f"Zero intra-repo file collisions across {len(pkgs)} packages ({len(file_owners)} files)")

    if not config_install_found:
        warn("NO_CONFIG_PKG", "omarchy-j604-config not present in release directory")

    # Optional extra package directories (e.g., upstream companions like aurora-scripts)
    for extra_dir in (extra_pkg_dirs or []):
        for pkg_path in list_pkg_archives(extra_dir):
            fname = os.path.basename(pkg_path)
            tf = open_tar_auto(pkg_path)
            try:
                for m in tf.getmembers():
                    name = normalize_tar_name(m.name)
                    if m.isfile() and SYSTEMD_UNIT_RE.match(name) and (m.mode & 0o111) != 0:
                        fail(
                            "EXTRA_EXEC_SYSTEMD_UNIT",
                            f"[extra:{fname}] executable systemd unit {name} (mode {oct(m.mode & 0o7777)}, expected 0644)",
                        )
                    if m.isfile() and (
                        name.startswith("usr/lib/modprobe.d/") or name.startswith("etc/modprobe.d/")
                    ):
                        txt = tf.extractfile(m).read().decode("utf-8", errors="replace")
                        for lineno, line in enumerate(txt.splitlines(), 1):
                            code = line.split("#", 1)[0].strip()
                            for bad in BANNED_MODPROBE_PARAMS:
                                if code and re.search(rf"\b{re.escape(bad)}\b", code):
                                    fail(
                                        "EXTRA_STALE_MODPROBE_PARAM",
                                        f"[extra:{fname}] stale param '{bad}' in {name}:{lineno} -> {code}",
                                    )
            finally:
                tf.close()

    if not any(c.startswith("EXEC_SYSTEMD") for c, _ in fails):
        ok("Zero executable (+x) systemd unit files in release dir")
    if not any(c.startswith("STALE_MODPROBE") for c, _ in fails):
        ok("Zero stale modprobe.d parameters in release dir")
    if not any(c.startswith("PYCACHE") for c, _ in fails):
        ok("Zero venv/__pycache__ bloat failures in release dir")
    if not any(c.startswith("VERCMP_") for c, _ in fails):
        ok(f"All {len(pkgs)} packages pass vercmp upstream ordering gate")

    return passes, warns, fails


def main():
    ap = argparse.ArgumentParser(description="Pre-publish [j604] drift and anti-regression gate")
    ap.add_argument("--release-dir", default=DEFAULT_RELEASE_DIR, help="Path to j604-release directory")
    ap.add_argument("--dbs-dir", default=DEFAULT_DBS_DIR, help="Path to upstream pacman .db directory")
    ap.add_argument("--refresh-dbs", action="store_true", help="Fetch fresh upstream .db files into --dbs-dir first")
    ap.add_argument("--strict-pycache", action="store_true", help="Fail on any .pyc/__pycache__ even in system site-packages")
    ap.add_argument("--extra-pkg-dir", action="append", default=[], help="Additional package dir to scan for unit/modprobe issues")
    args = ap.parse_args()

    if args.refresh_dbs:
        print(f"==> Refreshing upstream pacman DBs into {args.dbs_dir}")
        refresh_upstream_dbs(args.dbs_dir)

    print(f"=== [j604] Drift & Anti-Regression Audit ===")
    print(f"  Release dir : {args.release_dir}")
    print(f"  Upstream DBs: {args.dbs_dir}")

    passes, warns, fails = audit_directory(
        args.release_dir,
        args.dbs_dir,
        strict_pycache=args.strict_pycache,
        extra_pkg_dirs=args.extra_pkg_dir,
    )

    print("\n--- PASS ---")
    for msg in passes:
        print(f"  [PASS] {msg}")

    if warns:
        print("\n--- WARN ---")
        for code, msg in warns:
            print(f"  [WARN] [{code}] {msg}")

    if fails:
        print("\n--- FAIL ---")
        for code, msg in fails:
            print(f"  [FAIL] [{code}] {msg}")

    print(f"\nSummary: {len(passes)} PASS | {len(warns)} WARN | {len(fails)} FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
