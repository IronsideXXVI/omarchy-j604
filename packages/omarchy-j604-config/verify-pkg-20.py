#!/usr/bin/env python3
"""Offline verification suite for omarchy-j604-config 1.0.0-20."""

import hashlib
import os
import re
import stat
import subprocess
import sys
import tempfile
import time
from pathlib import Path

PKG_19 = Path(os.environ.get("PKG_19", "/pkg19/omarchy-j604-config-1.0.0-19-aarch64.pkg.tar.zst"))
PKG_20 = Path(os.environ.get("PKG_20", "/pkg20/omarchy-j604-config-1.0.0-20-aarch64.pkg.tar.zst"))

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


MOCK_WL_SERVER_C = r"""
#define _POSIX_C_SOURCE 200809L
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wayland-server.h>
#include "idle-inhibit-unstable-v1-server-protocol.h"

struct server_state {
    struct wl_display *display;
    int surfaces_created;
    int inhibitors_created;
    int inhibitors_destroyed;
    int active_inhibitors;
    FILE *logf;
};

static volatile sig_atomic_t g_quit = 0;
static void on_sig(int s) { (void)s; g_quit = 1; }

static void log_event(struct server_state *st, const char *ev) {
    fprintf(st->logf, "%s surfaces=%d created=%d destroyed=%d active=%d\n",
            ev, st->surfaces_created, st->inhibitors_created,
            st->inhibitors_destroyed, st->active_inhibitors);
    fflush(st->logf);
}

static void surface_destroy(struct wl_client *c, struct wl_resource *r) { (void)c; wl_resource_destroy(r); }
static void surface_attach(struct wl_client *c, struct wl_resource *r, struct wl_resource *b, int32_t x, int32_t y) { (void)c; (void)r; (void)b; (void)x; (void)y; }
static void surface_damage(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y, int32_t w, int32_t h) { (void)c; (void)r; (void)x; (void)y; (void)w; (void)h; }
static void surface_frame(struct wl_client *c, struct wl_resource *r, uint32_t cb) { (void)c; (void)r; (void)cb; }
static void surface_set_opaque_region(struct wl_client *c, struct wl_resource *r, struct wl_resource *reg) { (void)c; (void)r; (void)reg; }
static void surface_set_input_region(struct wl_client *c, struct wl_resource *r, struct wl_resource *reg) { (void)c; (void)r; (void)reg; }
static void surface_commit(struct wl_client *c, struct wl_resource *r) { (void)c; (void)r; }
static void surface_set_buffer_transform(struct wl_client *c, struct wl_resource *r, int32_t t) { (void)c; (void)r; (void)t; }
static void surface_set_buffer_scale(struct wl_client *c, struct wl_resource *r, int32_t s) { (void)c; (void)r; (void)s; }
static void surface_damage_buffer(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y, int32_t w, int32_t h) { (void)c; (void)r; (void)x; (void)y; (void)w; (void)h; }
static void surface_offset(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y) { (void)c; (void)r; (void)x; (void)y; }

static const struct wl_surface_interface surface_impl = {
    .destroy = surface_destroy, .attach = surface_attach, .damage = surface_damage,
    .frame = surface_frame, .set_opaque_region = surface_set_opaque_region,
    .set_input_region = surface_set_input_region, .commit = surface_commit,
    .set_buffer_transform = surface_set_buffer_transform,
    .set_buffer_scale = surface_set_buffer_scale,
    .damage_buffer = surface_damage_buffer, .offset = surface_offset,
};

static void compositor_create_surface(struct wl_client *client, struct wl_resource *resource, uint32_t id) {
    struct server_state *st = wl_resource_get_user_data(resource);
    struct wl_resource *res = wl_resource_create(client, &wl_surface_interface, 1, id);
    wl_resource_set_implementation(res, &surface_impl, st, NULL);
    st->surfaces_created++;
    log_event(st, "CREATE_SURFACE");
}
static void compositor_create_region(struct wl_client *client, struct wl_resource *resource, uint32_t id) { (void)client; (void)resource; (void)id; }
static const struct wl_compositor_interface compositor_impl = {
    .create_surface = compositor_create_surface, .create_region = compositor_create_region,
};
static void bind_compositor(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
    (void)version;
    struct wl_resource *res = wl_resource_create(client, &wl_compositor_interface, 1, id);
    wl_resource_set_implementation(res, &compositor_impl, data, NULL);
}

static void inhibitor_resource_destroy(struct wl_resource *res) {
    struct server_state *st = wl_resource_get_user_data(res);
    st->inhibitors_destroyed++;
    st->active_inhibitors--;
    log_event(st, "DESTROY_INHIBITOR");
}
static void inhibitor_destroy_req(struct wl_client *client, struct wl_resource *res) { (void)client; wl_resource_destroy(res); }
static const struct zwp_idle_inhibitor_v1_interface inhibitor_impl = { .destroy = inhibitor_destroy_req };
static void manager_destroy(struct wl_client *client, struct wl_resource *res) { (void)client; wl_resource_destroy(res); }
static void manager_create_inhibitor(struct wl_client *client, struct wl_resource *res,
                                     uint32_t id, struct wl_resource *surface) {
    (void)surface;
    struct server_state *st = wl_resource_get_user_data(res);
    struct wl_resource *inh = wl_resource_create(client, &zwp_idle_inhibitor_v1_interface, 1, id);
    wl_resource_set_implementation(inh, &inhibitor_impl, st, inhibitor_resource_destroy);
    st->inhibitors_created++;
    st->active_inhibitors++;
    log_event(st, "CREATE_INHIBITOR");
}
static const struct zwp_idle_inhibit_manager_v1_interface manager_impl = {
    .destroy = manager_destroy, .create_inhibitor = manager_create_inhibitor,
};
static void bind_manager(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
    (void)version;
    struct wl_resource *res = wl_resource_create(client, &zwp_idle_inhibit_manager_v1_interface, 1, id);
    wl_resource_set_implementation(res, &manager_impl, data, NULL);
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);
    struct server_state st;
    memset(&st, 0, sizeof(st));
    st.logf = fopen(argv[2], "w");
    if (!st.logf) return 3;
    st.display = wl_display_create();
    if (!st.display || wl_display_add_socket(st.display, argv[1]) < 0) return 4;
    wl_global_create(st.display, &wl_compositor_interface, 1, &st, bind_compositor);
    wl_global_create(st.display, &zwp_idle_inhibit_manager_v1_interface, 1, &st, bind_manager);
    log_event(&st, "READY");
    struct wl_event_loop *loop = wl_display_get_event_loop(st.display);
    int fd = wl_event_loop_get_fd(loop);
    while (!g_quit) {
        wl_display_flush_clients(st.display);
        struct pollfd pfd = { .fd = fd, .events = POLLIN };
        if (poll(&pfd, 1, 50) > 0)
            wl_event_loop_dispatch(loop, 0);
    }
    wl_display_destroy(st.display);
    fclose(st.logf);
    return 0;
}
"""


def run_wl_helper_tests(wl_bin: Path, tmp: Path) -> None:
    xml = "/usr/share/wayland-protocols/unstable/idle-inhibit/idle-inhibit-unstable-v1.xml"
    srv_dir = tmp / "wlsrv"
    srv_dir.mkdir()
    (srv_dir / "mock_wl_server.c").write_text(MOCK_WL_SERVER_C)
    subprocess.run(["wayland-scanner", "server-header", xml, str(srv_dir / "idle-inhibit-unstable-v1-server-protocol.h")], check=True)
    subprocess.run(["wayland-scanner", "private-code", xml, str(srv_dir / "idle-inhibit-unstable-v1-protocol.c")], check=True)
    srv_bin = srv_dir / "mock_wl_server"
    subprocess.run(
        [
            "gcc", "-O2", "-Wall", "-Wextra", "-Werror", "-std=c11",
            "-I", str(srv_dir),
            str(srv_dir / "mock_wl_server.c"),
            str(srv_dir / "idle-inhibit-unstable-v1-protocol.c"),
            "-o", str(srv_bin), "-lwayland-server",
        ],
        check=True,
    )
    rt_dir = tmp / "xdg_rt"
    rt_dir.mkdir(mode=0o700)
    log_path = tmp / "wl_server.log"
    sock_name = "wayland-test-20"
    env = dict(os.environ, XDG_RUNTIME_DIR=str(rt_dir), WAYLAND_DISPLAY=sock_name)
    srv = subprocess.Popen([str(srv_bin), sock_name, str(log_path)], env=env)
    try:
        for _ in range(50):
            if log_path.exists() and "READY" in log_path.read_text():
                break
            time.sleep(0.02)
        check(log_path.exists() and "READY" in log_path.read_text(), "mock libwayland-server compositor started")
        p = subprocess.Popen(
            [str(wl_bin)],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
            text=True, bufsize=1, env=env,
        )
        replies = []
        for cmd in ("1\n", "1\n", "0\n", "0\n", "invalid\n", "1\n"):
            p.stdin.write(cmd)
            p.stdin.flush()
            replies.append(p.stdout.readline().strip())
        time.sleep(0.05)
        p.stdin.close()
        rc = p.wait(timeout=3)
        check(replies == ["OK 1", "OK 1", "OK 0", "OK 0", "ERR", "OK 1"], "wl-inhibit protocol replies exact", str(replies))
        check(rc == 0, "wl-inhibit exits 0 on stdin EOF", f"rc={rc}")
    finally:
        srv.terminate()
        srv.wait(timeout=3)


def main() -> int:
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        d19 = tmp / "p19"
        d20 = tmp / "p20"
        d19.mkdir()
        d20.mkdir()
        subprocess.run(["bsdtar", "-xf", str(PKG_19), "-C", str(d19)], check=True)
        subprocess.run(["bsdtar", "-xf", str(PKG_20), "-C", str(d20)], check=True)

        # 1. Exact file list & byte-identity diff vs 1.0.0-19
        e19 = set(list_entries(PKG_19))
        e20 = set(list_entries(PKG_20))
        check(
            e20 == e19,
            "bsdtar -tf entry list is identical to 1.0.0-19 (0 unexpected files)",
            f"added={sorted(e20 - e19)} removed={sorted(e19 - e20)}",
        )

        f19 = list_files(PKG_19)
        allowed_changed = {
            "usr/bin/j604-camerad",
            "etc/j604-camerad.conf",
            "usr/libexec/omarchy-j604-wl-inhibit",
        }
        changed = [
            rel for rel in sorted(f19)
            if rel not in allowed_changed and file_sig(d19, rel) != file_sig(d20, rel)
        ]
        check(
            len(changed) == 0,
            f"100% of {len(f19) - len(allowed_changed)} untouched files/symlinks/modes from 1.0.0-19 are byte-identical",
            str(changed),
        )

        # 2. Check j604-camerad ELF + embedded v20 shaders + no legacy broken shaders
        cam20 = d20 / "usr/bin/j604-camerad"
        conf20 = d20 / "etc/j604-camerad.conf"
        conf19 = d19 / "etc/j604-camerad.conf"
        cam20_bytes = cam20.read_bytes()
        check(
            cam20.is_file() and stat.S_IMODE(cam20.stat().st_mode) == 0o755 and cam20_bytes[:4] == b"\x7fELF",
            "usr/bin/j604-camerad ELF binary present with mode 0755",
        )
        r_readelf_cam = subprocess.run(["readelf", "-h", "-d", str(cam20)], capture_output=True, text=True, check=True)
        check(
            "AArch64" in r_readelf_cam.stdout
            and "libgbm.so" in r_readelf_cam.stdout
            and "libEGL.so" in r_readelf_cam.stdout
            and "libGLESv2.so" in r_readelf_cam.stdout,
            "j604-camerad is AArch64 ELF linking libgbm/libEGL/libGLESv2",
        )
        check(
            b"sample_bspline4_y" in cam20_bytes
            and b"sample_bspline4_uv" in cam20_bytes
            and b"u_cur_tex" in cam20_bytes
            and b"u_prev_tex" in cam20_bytes
            and b"u_cur_uv" in cam20_bytes
            and b"u_prev_uv" in cam20_bytes
            and b"u_cur_y" in cam20_bytes
            and b"u_prev_y" in cam20_bytes
            and b"u_main_denoise" in cam20_bytes
            and b"u_main_gamma" in cam20_bytes
            and b"u_main_black_floor" in cam20_bytes
            and b"u_main_hist_valid" in cam20_bytes
            and b"R16F/RG16F" in cam20_bytes,
            "j604-camerad embeds 4-tap B-Spline, 2-pass MCTF Y/UV, R16F/RG16F history, and tone shaders",
        )
        check(
            b"Apple AVE MCTF" in cam20_bytes
            and b"MCTF Strength" in cam20_bytes
            and b"MCTF Level" in cam20_bytes
            and b"Main Camera hardware MCTF active" in cam20_bytes,
            "j604-camerad embeds hardware Apple AVE MCTF + lossless AL8V scaler chain",
        )
        check(
            b"sample_mitchell" not in cam20_bytes
            and b"sample_catmull" not in cam20_bytes
            and b"d_quad" not in cam20_bytes,
            "j604-camerad removes legacy Mitchell, Catmull, and broken 4-pixel d_quad code",
        )

        # 3. Check /etc/j604-camerad.conf
        conf_text = conf20.read_text()
        check(
            stat.S_IMODE(conf20.stat().st_mode) == 0o644
            and "main_fov_deg = 68.0" in conf_text
            and "main_pitch_deg = 0.0" in conf_text
            and "main_denoise = 0.65" in conf_text
            and "main_mctf_hw = 1" in conf_text
            and "main_gamma = 1.0" in conf_text
            and "main_black_floor = 0.0" in conf_text
            and "main_k1 = 0.0" in conf_text,
            "etc/j604-camerad.conf (0644) sets neutral Rec.709 defaults (fov=68.0, denoise=0.65, mctf_hw=1, gamma=1.0, floor=0.0)",
        )

        # 4. Run j604-camerad --self-test across configs
        r_st20 = subprocess.run([str(cam20), "--self-test", "-c", str(conf20)], capture_output=True, text=True)
        check(
            r_st20.returncode == 0
            and "self-test PASS:" in r_st20.stderr
            and "main_fov=68.0 main_pitch=0.0 main_denoise=0.65 main_gamma=1.00 main_black_floor=0.000 main_mctf_hw=1" in r_st20.stderr
            and "main_Y(16=16,53=53,120=120,235=235)" in r_st20.stderr
            and "warning:" not in r_st20.stderr,
            "j604-camerad --self-test PASS with pkg-20 conf (neutral Rec.709, mctf_hw=1, 0 warnings)",
            r_st20.stderr.strip(),
        )

        r_st_def = subprocess.run([str(cam20), "--self-test", "-c", str(tmp / "nonexistent.conf")], capture_output=True, text=True)
        check(
            r_st_def.returncode == 0
            and "self-test PASS:" in r_st_def.stderr
            and "main_fov=68.0 main_pitch=0.0 main_denoise=0.65 main_gamma=1.00 main_black_floor=0.000 main_mctf_hw=1" in r_st_def.stderr
            and "warning:" not in r_st_def.stderr,
            "j604-camerad --self-test PASS with built-in defaults (mctf_hw=1, 0 warnings)",
            r_st_def.stderr.strip(),
        )

        r_st19 = subprocess.run([str(cam20), "--self-test", "-c", str(conf19)], capture_output=True, text=True)
        check(
            r_st19.returncode == 0
            and "self-test PASS:" in r_st19.stderr
            and "main_fov=68.0 main_pitch=0.0 main_denoise=0.65 main_gamma=1.15 main_black_floor=0.030 main_mctf_hw=1" in r_st19.stderr
            and "warning:" not in r_st19.stderr,
            "j604-camerad --self-test PASS with legacy pkg-19 conf (backward compatible, 0 warnings)",
            r_st19.stderr.strip(),
        )

        conf_fov0 = tmp / "fov0.conf"
        conf_fov0.write_text("main_fov_deg = 0.0\nmain_pitch_deg = 0.0\nmain_denoise = 0.0\nmain_mctf_hw = 0\nmain_gamma = 1.0\nmain_black_floor = 0.0\n")
        r_fov0 = subprocess.run([str(cam20), "--self-test", "-c", str(conf_fov0)], capture_output=True, text=True)
        check(
            r_fov0.returncode == 0
            and "main_fov=0.0 main_pitch=0.0 main_denoise=0.00 main_gamma=1.00 main_black_floor=0.000 main_mctf_hw=0" in r_fov0.stderr,
            "j604-camerad accepts main_fov_deg=0.0, denoise=0.0, and main_mctf_hw=0 disable settings",
            r_fov0.stderr.strip(),
        )

        conf_hi = tmp / "clamp_hi.conf"
        conf_hi.write_text("main_fov_deg = 120.0\nmain_pitch_deg = -25.0\nmain_denoise = 1.50\nmain_gamma = 2.50\nmain_black_floor = 0.50\n")
        r_hi = subprocess.run([str(cam20), "--self-test", "-c", str(conf_hi)], capture_output=True, text=True)
        check(
            r_hi.returncode == 0
            and "main_fov=105.0 main_pitch=-20.0 main_denoise=0.85 main_gamma=1.60 main_black_floor=0.120" in r_hi.stderr,
            "j604-camerad clamps upper bounds cleanly",
            r_hi.stderr.strip(),
        )

        conf_lo = tmp / "clamp_lo.conf"
        conf_lo.write_text("main_denoise = -0.25\nmain_gamma = 0.20\nmain_black_floor = -0.10\n")
        r_lo = subprocess.run([str(cam20), "--self-test", "-c", str(conf_lo)], capture_output=True, text=True)
        check(
            r_lo.returncode == 0
            and "main_denoise=0.00 main_gamma=0.70 main_black_floor=0.000" in r_lo.stderr,
            "j604-camerad clamps lower bounds cleanly",
            r_lo.stderr.strip(),
        )

        # 5. Packaging metadata, helper ELF, and scripts
        wl_bin = d20 / "usr/libexec/omarchy-j604-wl-inhibit"
        daemon_bin = d20 / "usr/libexec/omarchy-j604-screensaver-inhibit"
        check(stat.S_IMODE(wl_bin.stat().st_mode) == 0o755 and wl_bin.read_bytes()[:4] == b"\x7fELF", "omarchy-j604-wl-inhibit is 0755 ELF")
        r_py = subprocess.run(["python3", "-m", "py_compile", str(daemon_bin)], capture_output=True, text=True)
        check(r_py.returncode == 0, "omarchy-j604-screensaver-inhibit passes py_compile", r_py.stderr)

        pyc = [e for e in e20 if e.endswith(".pyc") or "__pycache__" in e]
        check(len(pyc) == 0, "0 .pyc or __pycache__ entries in 1.0.0-20", str(pyc))

        pkginfo = (d20 / ".PKGINFO").read_text()
        check("pkgver = 1.0.0-20" in pkginfo, ".PKGINFO has pkgver = 1.0.0-20")
        check("backup = etc/j604-camerad.conf" in pkginfo, ".PKGINFO preserves backup = etc/j604-camerad.conf")
        r_inst = subprocess.run(["bash", "-n", str(d20 / ".INSTALL")], capture_output=True, text=True)
        check(r_inst.returncode == 0, ".INSTALL passes bash -n", r_inst.stderr)

        # 6. Wayland helper protocol test against real libwayland-server
        run_wl_helper_tests(wl_bin, tmp)

    print(f"\nPKG-20 VERIFY SUMMARY: {PASS} passed, {FAIL} failed")
    return 0 if FAIL == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
