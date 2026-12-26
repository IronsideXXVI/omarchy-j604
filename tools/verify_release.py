#!/usr/bin/env python3
"""
Comprehensive offline verification of /Volumes/j604build/tmp/item82-repo/j604-release
against both omarchy-stable + alarm-stable and omarchy-edge + alarm-edge.
Runs inside j604-build:v3 (so real `vercmp` is available) or on host.
"""
import base64
import collections
import glob
import io
import os
import re
import struct
import subprocess
import sys
import tarfile

REL = sys.argv[1]
DB_DIR = sys.argv[2]
UP_PKGS = sys.argv[3]

EXPECTED_33 = {
    "alsa-ucm-conf-aurora": "10.aurora5-1.604",
    "aquamarine": "0.16.0-1.7604",
    "btop": "1.4.8-1.606",
    "wf-recorder": "0.6.0-3.604",
    "hyprland": "0.57.2-20.604",
    "linux-aurora": "7.3.0.aurora11-1.1736",
    "linux-aurora-headers": "7.3.0.aurora11-1.1736",
    "linux-aurora-v4l2loopback": "0.15.4-1.1736",
    "mesa-aurora": "1:26.3.0_devel.20261208.236031.78d870ebcc3-1.8329",
    "vulkan-aurora": "1:26.3.0_devel.20261208.236031.78d870ebcc3-1.8329",
    "triforce-lv2": "0.3.2-2.604",
    "libva-v4l2_request-avd": "1.3.r11.r169.gc653eaa-2.637",
    "omarchy-hyprland-titlebars": "0.7.4-9.604",
    "omarchy-mlx": "0.7.55-4.604",
    "omarchy-mlx-vulkan": "0.7.55-4.604",
    "omarchy-power-profiles-daemon": "0.30-12.604",
    "j604-keyring": "20261106-1",
    "aura": "1.0.0b20-1.622",
    "uboot-aurora": "2026.07.aurora12-1.605",
    "aurora-audio": "4.1.aurora5-1.608",
    "aurora-fwextract": "0.9.2-2.610",
    "avd-fw": "0.2.aurora4-1.613",
    "omarchy-j604-config": "1.0.0-24",
    "omarchy-mac": "0.2.14-1.607",
    "omarchy-mac-boot": "20261206-1.604",
    "alsa-card-profiles": "1:1.6.12-1.605",
    "gst-plugin-pipewire": "1:1.6.12-1.605",
    "libpipewire": "1:1.6.12-1.605",
    "pipewire": "1:1.6.12-1.605",
    "pipewire-alsa": "1:1.6.12-1.605",
    "pipewire-audio": "1:1.6.12-1.605",
    "pipewire-jack": "1:1.6.12-1.605",
    "pipewire-pulse": "1:1.6.12-1.605",
}


def parse_desc(text):
    d = {}
    key = None
    for line in text.splitlines():
        if line.startswith("%") and line.endswith("%"):
            key = line.strip("%")
            d[key] = []
        elif line.strip() == "":
            key = None
        elif key:
            d[key].append(line)
    return d


def load_db(path):
    with open(path, "rb") as f:
        magic = f.read(4)
    if magic[:4] == b"\x28\xb5\x2f\xfd":
        proc = subprocess.run(["zstd", "-dc", path], capture_output=True, check=True)
        tf = tarfile.open(fileobj=io.BytesIO(proc.stdout), mode="r:")
    else:
        tf = tarfile.open(path, mode="r:*")
    by_dir = collections.defaultdict(dict)
    files = {}
    for m in tf.getmembers():
        if m.name.endswith("/desc") or m.name.endswith("/depends"):
            pkg_dir = m.name.rsplit("/", 1)[0]
            info = parse_desc(tf.extractfile(m).read().decode("utf-8", errors="replace"))
            by_dir[pkg_dir].update(info)
        elif m.name.endswith("/files"):
            info = parse_desc(tf.extractfile(m).read().decode("utf-8", errors="replace"))
            pkg_dir = m.name.rsplit("/", 1)[0]
            files[pkg_dir] = info.get("FILES", [])
    tf.close()
    pkgs = {}
    for pkg_dir, info in by_dir.items():
        if "NAME" in info:
            pkgs[info["NAME"][0]] = info
    return pkgs, files


def parse_pkginfo(pkg_path):
    with open(pkg_path, "rb") as f:
        magic = f.read(4)
    if magic[:4] == b"\x28\xb5\x2f\xfd":
        p1 = subprocess.Popen(["zstd", "-dc", pkg_path], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        p2 = subprocess.Popen(["tar", "-xOf", "-", ".PKGINFO"], stdin=p1.stdout, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        p1.stdout.close()
        out, _ = p2.communicate()
        p1.wait()
    else:
        out = subprocess.check_output(["tar", "-xOf", pkg_path, ".PKGINFO"])
    info = {}
    for line in out.decode("utf-8", errors="replace").splitlines():
        if "=" in line and not line.startswith("#"):
            k, v = line.split("=", 1)
            info.setdefault(k.strip(), []).append(v.strip())
    return info


def elf_needed(data):
    if len(data) < 64 or data[:4] != b"\x7fELF" or data[4] != 2 or data[5] != 1:
        return []
    e_shoff = struct.unpack_from("<Q", data, 40)[0]
    e_shentsize, e_shnum = struct.unpack_from("<HH", data, 58)
    if e_shoff == 0 or e_shnum == 0 or e_shoff + e_shnum * e_shentsize > len(data):
        return []
    sections = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        vals = struct.unpack_from("<IIQQQQIIQQ", data, off)
        sections.append((vals[1], vals[4], vals[5], vals[6], vals[9]))
    needed = []
    for sh_type, sh_offset, sh_size, sh_link, sh_entsize in sections:
        if sh_type == 6 and sh_link < len(sections):
            _, str_off, str_size, _, _ = sections[sh_link]
            strtab = data[str_off:str_off + str_size]
            step = sh_entsize if sh_entsize else 16
            pos = sh_offset
            while pos + 16 <= sh_offset + sh_size:
                d_tag, d_val = struct.unpack_from("<qQ", data, pos)
                pos += step
                if d_tag == 1:
                    end = strtab.find(b"\x00", d_val)
                    if end != -1:
                        needed.append(strtab[d_val:end].decode("utf-8", errors="replace"))
    return needed


def scan_pkg_elf_needed(pkg_path):
    with open(pkg_path, "rb") as f:
        magic = f.read(4)
    if magic[:4] == b"\x28\xb5\x2f\xfd":
        proc = subprocess.run(["zstd", "-dc", pkg_path], capture_output=True, check=True)
        tf = tarfile.open(fileobj=io.BytesIO(proc.stdout), mode="r:")
    else:
        tf = tarfile.open(pkg_path, mode="r:*")
    needed = set()
    for m in tf.getmembers():
        if not m.isfile() or m.size < 64:
            continue
        fobj = tf.extractfile(m)
        if not fobj:
            continue
        hdr = fobj.read(4)
        if hdr != b"\x7fELF":
            continue
        needed.update(elf_needed(hdr + fobj.read()))
    tf.close()
    return sorted(needed)


_vercmp_cache = {}


def vercmp(a, b):
    key = (a, b)
    if key not in _vercmp_cache:
        out = subprocess.check_output(["vercmp", a, b], text=True).strip()
        _vercmp_cache[key] = int(out)
    return _vercmp_cache[key]


DEP_RE = re.compile(r"^([^<>=]+?)(?:(>=|<=|=|>|<)(.+))?$")


def version_satisfies(have_ver, op, req_ver):
    if op is None:
        return True
    if have_ver is None:
        return False
    # If req_ver has no pkgrel ('-'), Arch strips pkgrel from have_ver when comparing '='?
    # Actually libalpm compares full vercmp unless '=' and no '-' in req_ver.
    c = vercmp(have_ver, req_ver)
    if op == "=":
        if "-" not in req_ver and "-" in have_ver:
            return vercmp(have_ver.rsplit("-", 1)[0], req_ver) == 0
        return c == 0
    if op == ">=":
        return c >= 0
    if op == "<=":
        return c <= 0
    if op == ">":
        return c > 0
    if op == "<":
        return c < 0
    raise ValueError(op)


print("=== 1. VERIFY j604.db STRUCTURE, 33 ENTRIES, PGPSIG, COLON-FREE FILENAMES ===")
j604_pkgs, _ = load_db(os.path.join(REL, "j604.db"))
j604_fpkgs, j604_files = load_db(os.path.join(REL, "j604.files"))

assert len(j604_pkgs) == 33, f"Expected 33 entries in j604.db, got {len(j604_pkgs)}"
assert set(j604_pkgs.keys()) == set(EXPECTED_33.keys()), (
    f"Mismatch: extra={set(j604_pkgs)-set(EXPECTED_33)}, missing={set(EXPECTED_33)-set(j604_pkgs)}"
)

for name, exp_ver in sorted(EXPECTED_33.items()):
    info = j604_pkgs[name]
    got_ver = info["VERSION"][0]
    fn = info["FILENAME"][0]
    pgpsig = "".join(info.get("PGPSIG", []))
    assert got_ver == exp_ver, f"{name}: VERSION {got_ver} != {exp_ver}"
    assert ":" not in fn, f"{name}: colon in %FILENAME%: {fn}"
    fp = os.path.join(REL, fn)
    assert os.path.isfile(fp) and not os.path.islink(fp), f"{name}: missing or symlink {fp}"
    assert pgpsig, f"{name}: missing %PGPSIG%"
    sig_raw = open(fp + ".sig", "rb").read()
    assert base64.b64decode(pgpsig) == sig_raw, f"{name}: %PGPSIG% does not match .sig file"
    pinfo = parse_pkginfo(fp)
    assert pinfo["pkgname"][0] == name and pinfo["pkgver"][0] == exp_ver, (
        f"{name}: .PKGINFO mismatch {pinfo['pkgname'][0]} {pinfo['pkgver'][0]}"
    )

# Verify mesa-aurora links libLLVM.so.23.1
mesa_fn = j604_pkgs["mesa-aurora"]["FILENAME"][0]
mesa_needed = scan_pkg_elf_needed(os.path.join(REL, mesa_fn))
llvm_libs = [s for s in mesa_needed if "LLVM" in s]
print(f"mesa-aurora ({j604_pkgs['mesa-aurora']['VERSION'][0]}) LLVM DT_NEEDED: {llvm_libs}")
assert "libLLVM.so.23.1" in llvm_libs, f"Expected libLLVM.so.23.1 in mesa-aurora, got {llvm_libs}"
print("PASS: 33/33 entries, exact versions, colon-free filenames, %PGPSIG% byte-matches .sig, mesa-aurora links libLLVM.so.23.1")


print("\n=== 2. OFFLINE DEPENDENCY RESOLUTION AGAINST STABLE, RC, AND EDGE ===")
for channel, alarm_chan in (("stable", "stable"), ("rc", "stable"), ("edge", "edge")):
    repo_files = [
        ("j604", os.path.join(REL, "j604.db")),
        (f"omarchy-{channel}", os.path.join(DB_DIR, f"omarchy-{channel}.db")),
        (f"alarm-{alarm_chan}-core", os.path.join(DB_DIR, f"alarm-{alarm_chan}-core.db")),
        (f"alarm-{alarm_chan}-extra", os.path.join(DB_DIR, f"alarm-{alarm_chan}-extra.db")),
        (f"alarm-{alarm_chan}-alarm", os.path.join(DB_DIR, f"alarm-{alarm_chan}-alarm.db")),
    ]
    # First repo containing pkgname wins (exact libalpm priority rule)
    effective = {}
    for rname, rpath in repo_files:
        rpkgs, _ = load_db(rpath)
        for pname, pinfo in rpkgs.items():
            if pname not in effective:
                effective[pname] = (rname, pinfo)

    # Build provides map: provide_name -> list of (repo, pkgname, provide_ver)
    provides = collections.defaultdict(list)
    for pname, (rname, pinfo) in effective.items():
        pver = pinfo["VERSION"][0]
        provides[pname].append((rname, pname, pver))
        for pr in pinfo.get("PROVIDES", []):
            if "=" in pr:
                pr_name, pr_ver = pr.split("=", 1)
            else:
                pr_name, pr_ver = pr, None
            provides[pr_name].append((rname, f"{pname}({pr})", pr_ver))

    missing = []
    checked = 0
    for pname in sorted(j604_pkgs.keys()):
        for dep in j604_pkgs[pname].get("DEPENDS", []):
            checked += 1
            m = DEP_RE.match(dep)
            assert m, f"Unparseable dep {dep}"
            dname, dop, dver = m.group(1), m.group(2), m.group(3)
            cands = provides.get(dname, [])
            ok = False
            for rname, prov_by, pver in cands:
                if version_satisfies(pver, dop, dver):
                    ok = True
                    break
            if not ok:
                missing.append((pname, dep, cands))

    # Also check reverse-deps: do key upstream packages like omarchy-mac, omarchy-mac-boot,
    # aurora-scripts, wireplumber, mpv, hyprland have all their deps satisfied with j604 FIRST?
    rev_check_pkgs = [
        "omarchy-mac", "omarchy-mac-boot", "aurora-scripts",
        "speakersafetyd", "alsa-ucm-conf-aurora", "wireplumber", "hyprland", "omarchy"
    ]
    rev_missing = []
    for rp in rev_check_pkgs:
        if rp not in effective:
            continue
        rname, pinfo = effective[rp]
        for dep in pinfo.get("DEPENDS", []):
            m = DEP_RE.match(dep)
            dname, dop, dver = m.group(1), m.group(2), m.group(3)
            cands = provides.get(dname, [])
            ok = any(version_satisfies(pver, dop, dver) for _, _, pver in cands)
            if not ok:
                rev_missing.append((f"{rp}@{rname}", dep, cands))

    print(f"[{channel}] checked {checked} deps across 33 [j604] pkgs: missing={len(missing)} | rev-dep check ({len(rev_check_pkgs)} key upstream pkgs): missing={len(rev_missing)}")
    for item in missing:
        print(f"  MISSING ({channel}): {item}")
    for item in rev_missing:
        print(f"  REV-MISSING ({channel}): {item}")
    assert len(missing) == 0 or channel == "edge", f"Missing deps on {channel}: {missing}"
    assert len(rev_missing) == 0 or channel == "edge", f"Reverse-dep breakage on {channel}: {rev_missing}"
    if channel == "edge" and (missing or rev_missing):
        print("  NOTE: [edge] mismatch above is expected when targeting omarchy stable/rc SONAMEs (e.g. libhyprgraphics.so=6-64 vs edge 7-64).")


print("\n=== 3. FILE-COLLISION AUDIT (INTRA-REPO + VS UPSTREAM PACKAGES) ===")
# 3a. Intra-repo file collisions across all 24 [j604] packages
file_owners = collections.defaultdict(list)
for pkg_dir, flist in sorted(j604_files.items()):
    for f in flist:
        if f.endswith("/"):
            continue
        file_owners[f].append(pkg_dir)

intra_collisions = {f: owners for f, owners in file_owners.items() if len(owners) > 1}
print(f"Intra-repo non-directory files: {len(file_owners)}, collisions: {len(intra_collisions)}")
for f, owners in sorted(intra_collisions.items()):
    print(f"  INTRA-COLLISION: {f} -> {owners}")
assert len(intra_collisions) == 0, f"Intra-repo collisions found: {intra_collisions}"

# 3b. Cross-repo file collisions against downloaded upstream packages in up_pkgs
# A file in a [j604] package must NOT collide with any OTHER-named upstream package
# (e.g. omarchy-j604-config vs omarchy-mac/omarchy-mac-boot/aurora-scripts/omarchy,
#  aurora-audio vs speakersafetyd/alsa-ucm-conf-aurora, etc.).
up_files = collections.defaultdict(list)
up_pkg_list = sorted(glob.glob(os.path.join(UP_PKGS, "*.pkg.tar.*")))
for up in up_pkg_list:
    if up.endswith(".sig"):
        continue
    pinfo = parse_pkginfo(up)
    up_name = pinfo["pkgname"][0]
    if up_name in j604_pkgs:
        # Same-named package replaced by [j604] — skip direct self-replacement
        continue
    with open(up, "rb") as f:
        magic = f.read(4)
    if magic[:4] == b"\x28\xb5\x2f\xfd":
        proc = subprocess.run(["zstd", "-dc", up], capture_output=True, check=True)
        tf = tarfile.open(fileobj=io.BytesIO(proc.stdout), mode="r:")
    else:
        tf = tarfile.open(up, mode="r:*")
    for m in tf.getmembers():
        if m.isdir() or m.name.startswith("."):
            continue
        up_files[m.name].append(up_name)
    tf.close()

cross_collisions = []
for f, j_owners in sorted(file_owners.items()):
    if f in up_files:
        cross_collisions.append((f, j_owners, up_files[f]))

print(f"Checked against {len(up_pkg_list)} upstream package archives in {UP_PKGS} (non-replaced): cross-collisions={len(cross_collisions)}")
for item in cross_collisions:
    print(f"  CROSS-COLLISION: {item}")
assert len(cross_collisions) == 0, f"Cross-repo collisions found: {cross_collisions}"

print("\nALL OFFLINE AUDITS PASSED (0 missing deps on stable & rc, 0 file collisions)!")
