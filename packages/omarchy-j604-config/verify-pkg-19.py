#!/usr/bin/env python3
"""Offline verification suite for omarchy-j604-config 1.0.0-19."""

import hashlib
import json
import os
import signal
import stat
import subprocess
import sys
import tempfile
import time
from pathlib import Path

PKG_18 = Path(os.environ.get("PKG_18", "/pkg18/omarchy-j604-config-1.0.0-18-aarch64.pkg.tar.zst"))
PKG_19 = Path(os.environ.get("PKG_19", "/pkg19/omarchy-j604-config-1.0.0-19-aarch64.pkg.tar.zst"))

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
#include <errno.h>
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
    int buffers_attached;
    int inhibitors_created;
    int inhibitors_destroyed;
    int active_inhibitors;
    FILE *logf;
};

static volatile sig_atomic_t g_quit = 0;

static void on_sig(int s) { (void)s; g_quit = 1; }

static void log_event(struct server_state *st, const char *ev) {
    fprintf(st->logf, "%s surfaces=%d buffers=%d created=%d destroyed=%d active=%d\n",
            ev, st->surfaces_created, st->buffers_attached,
            st->inhibitors_created, st->inhibitors_destroyed, st->active_inhibitors);
    fflush(st->logf);
}

static void surface_destroy(struct wl_client *c, struct wl_resource *r) {
    (void)c;
    wl_resource_destroy(r);
}
static void surface_attach(struct wl_client *c, struct wl_resource *r, struct wl_resource *buf, int32_t x, int32_t y) {
    (void)c; (void)buf; (void)x; (void)y;
    struct server_state *st = wl_resource_get_user_data(r);
    st->buffers_attached++;
    log_event(st, "SURFACE_ATTACH");
}
static void surface_damage(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y, int32_t w, int32_t h) {
    (void)c; (void)r; (void)x; (void)y; (void)w; (void)h;
}
static void surface_frame(struct wl_client *c, struct wl_resource *r, uint32_t cb) {
    (void)c; (void)r; (void)cb;
}
static void surface_set_opaque_region(struct wl_client *c, struct wl_resource *r, struct wl_resource *reg) {
    (void)c; (void)r; (void)reg;
}
static void surface_set_input_region(struct wl_client *c, struct wl_resource *r, struct wl_resource *reg) {
    (void)c; (void)r; (void)reg;
}
static void surface_commit(struct wl_client *c, struct wl_resource *r) {
    (void)c; (void)r;
}
static void surface_set_buffer_transform(struct wl_client *c, struct wl_resource *r, int32_t t) {
    (void)c; (void)r; (void)t;
}
static void surface_set_buffer_scale(struct wl_client *c, struct wl_resource *r, int32_t s) {
    (void)c; (void)r; (void)s;
}
static void surface_damage_buffer(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y, int32_t w, int32_t h) {
    (void)c; (void)r; (void)x; (void)y; (void)w; (void)h;
}
static void surface_offset(struct wl_client *c, struct wl_resource *r, int32_t x, int32_t y) {
    (void)c; (void)r; (void)x; (void)y;
}

static const struct wl_surface_interface surface_impl = {
    .destroy = surface_destroy,
    .attach = surface_attach,
    .damage = surface_damage,
    .frame = surface_frame,
    .set_opaque_region = surface_set_opaque_region,
    .set_input_region = surface_set_input_region,
    .commit = surface_commit,
    .set_buffer_transform = surface_set_buffer_transform,
    .set_buffer_scale = surface_set_buffer_scale,
    .damage_buffer = surface_damage_buffer,
    .offset = surface_offset,
};

static void compositor_create_surface(struct wl_client *client, struct wl_resource *resource, uint32_t id) {
    struct server_state *st = wl_resource_get_user_data(resource);
    struct wl_resource *res = wl_resource_create(client, &wl_surface_interface, 1, id);
    wl_resource_set_implementation(res, &surface_impl, st, NULL);
    st->surfaces_created++;
    log_event(st, "CREATE_SURFACE");
}

static void compositor_create_region(struct wl_client *client, struct wl_resource *resource, uint32_t id) {
    (void)client; (void)resource; (void)id;
}

static const struct wl_compositor_interface compositor_impl = {
    .create_surface = compositor_create_surface,
    .create_region = compositor_create_region,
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

static void inhibitor_destroy_req(struct wl_client *client, struct wl_resource *res) {
    (void)client;
    wl_resource_destroy(res);
}

static const struct zwp_idle_inhibitor_v1_interface inhibitor_impl = {
    .destroy = inhibitor_destroy_req,
};

static void manager_destroy(struct wl_client *client, struct wl_resource *res) {
    (void)client;
    wl_resource_destroy(res);
}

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
    .destroy = manager_destroy,
    .create_inhibitor = manager_create_inhibitor,
};

static void bind_manager(struct wl_client *client, void *data, uint32_t version, uint32_t id) {
    (void)version;
    struct wl_resource *res = wl_resource_create(client, &zwp_idle_inhibit_manager_v1_interface, 1, id);
    wl_resource_set_implementation(res, &manager_impl, data, NULL);
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    const char *sock_name = argv[1];
    const char *log_path = argv[2];
    signal(SIGTERM, on_sig);
    signal(SIGINT, on_sig);

    struct server_state st;
    memset(&st, 0, sizeof(st));
    st.logf = fopen(log_path, "w");
    if (!st.logf) return 3;

    st.display = wl_display_create();
    if (!st.display) return 4;
    if (wl_display_add_socket(st.display, sock_name) < 0) return 5;
    wl_global_create(st.display, &wl_compositor_interface, 1, &st, bind_compositor);
    wl_global_create(st.display, &zwp_idle_inhibit_manager_v1_interface, 1, &st, bind_manager);

    log_event(&st, "READY");
    struct wl_event_loop *loop = wl_display_get_event_loop(st.display);
    int fd = wl_event_loop_get_fd(loop);
    while (!g_quit) {
        wl_display_flush_clients(st.display);
        struct pollfd pfd = { .fd = fd, .events = POLLIN };
        int ret = poll(&pfd, 1, 50);
        if (ret > 0)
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
    sock_name = "wayland-test-16"
    env = dict(os.environ, XDG_RUNTIME_DIR=str(rt_dir), WAYLAND_DISPLAY=sock_name)

    srv = subprocess.Popen([str(srv_bin), sock_name, str(log_path)], env=env)
    try:
        for _ in range(50):
            if log_path.exists() and "READY" in log_path.read_text():
                break
            time.sleep(0.02)
        check(log_path.exists() and "READY" in log_path.read_text(), "mock libwayland-server compositor started")

        # 1. Protocol lifecycle: 1, 1 (idempotent), 0, 0 (idempotent), invalid, 1, EOF
        p = subprocess.Popen(
            [str(wl_bin)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
            env=env,
        )
        replies = []
        for cmd in ("1\n", "1\n", "0\n", "0\n", "invalid\n", "1\n"):
            p.stdin.write(cmd)
            p.stdin.flush()
            replies.append(p.stdout.readline().strip())
        time.sleep(0.05)
        p.stdin.close()
        rc = p.wait(timeout=3)
        check(
            replies == ["OK 1", "OK 1", "OK 0", "OK 0", "ERR", "OK 1"],
            "omarchy-j604-wl-inhibit stdin/stdout protocol replies exact",
            str(replies),
        )
        check(rc == 0, "omarchy-j604-wl-inhibit exits 0 on stdin EOF", f"rc={rc}")

        time.sleep(0.1)
        log_lines = log_path.read_text().splitlines()
        create_evs = [l for l in log_lines if l.startswith("CREATE_INHIBITOR")]
        destroy_evs = [l for l in log_lines if l.startswith("DESTROY_INHIBITOR")]
        attach_evs = [l for l in log_lines if l.startswith("SURFACE_ATTACH")]
        check(
            len(create_evs) == 2 and len(destroy_evs) == 2 and len(attach_evs) == 0,
            "Wayland server observed idempotent create(2), clean destroy(2), bare unmapped surface (0 buffers)",
            f"creates={len(create_evs)} destroys={len(destroy_evs)} attaches={len(attach_evs)}",
        )
        check(
            destroy_evs and "active=0" in destroy_evs[-1],
            "Wayland inhibitor cleanly destroyed on EOF (active=0)",
            destroy_evs[-1] if destroy_evs else "none",
        )

        # 2. Clean exit on SIGTERM
        p2 = subprocess.Popen(
            [str(wl_bin)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
            env=env,
        )
        p2.stdin.write("1\n")
        p2.stdin.flush()
        r2 = p2.stdout.readline().strip()
        p2.terminate()
        rc2 = p2.wait(timeout=3)
        check(r2 == "OK 1" and rc2 == 0, "omarchy-j604-wl-inhibit exits 0 cleanly on SIGTERM", f"r2={r2} rc2={rc2}")

        # 3. Non-zero exit on compositor disconnect
        p3 = subprocess.Popen(
            [str(wl_bin)],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            bufsize=1,
            env=env,
        )
        p3.stdin.write("1\n")
        p3.stdin.flush()
        r3 = p3.stdout.readline().strip()
        srv.terminate()
        srv.wait(timeout=3)
        rc3 = p3.wait(timeout=3)
        p3.stdin.close()
        check(
            r3 == "OK 1" and rc3 != 0,
            "omarchy-j604-wl-inhibit exits non-zero when Wayland display disconnects",
            f"r3={r3} rc3={rc3}",
        )

        # 4. Non-zero exit when WAYLAND_DISPLAY is missing/invalid
        bad_env = dict(os.environ, XDG_RUNTIME_DIR=str(rt_dir), WAYLAND_DISPLAY="nonexistent-wayland-99")
        r_bad = subprocess.run([str(wl_bin)], stdin=subprocess.DEVNULL, capture_output=True, env=bad_env, timeout=3)
        check(r_bad.returncode != 0, "omarchy-j604-wl-inhibit exits non-zero on unreachable WAYLAND_DISPLAY", f"rc={r_bad.returncode}")
    finally:
        if srv.poll() is None:
            srv.terminate()
            srv.wait(timeout=3)


DBUS_TEST_SCRIPT = r"""
import json
import os
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import gi
gi.require_version("Gio", "2.0")
gi.require_version("GLib", "2.0")
from gi.repository import Gio, GLib

DAEMON_BIN = sys.argv[1]
TMP = Path(sys.argv[2])

PASS = 0
FAIL = 0

def check(cond, name, detail=""):
    global PASS, FAIL
    if cond:
        PASS += 1
        print(f"PASS: [dbus] {name}")
    else:
        FAIL += 1
        print(f"FAIL: [dbus] {name}" + (f" ({detail})" if detail else ""), file=sys.stderr)

def dbus_call(conn, dest, path, iface, method, args=None):
    return conn.call_sync(
        dest, path, iface, method, args, None,
        Gio.DBusCallFlags.NONE, 5000, None
    )

def make_conn():
    addr = os.environ["DBUS_SESSION_BUS_ADDRESS"]
    return Gio.DBusConnection.new_for_address_sync(
        addr,
        Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION,
        None, None,
    )

def wait_for_owner(conn, name, expected_owned=True, timeout=5.0):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        (has_owner,) = dbus_call(
            conn, "org.freedesktop.DBus", "/org/freedesktop/DBus",
            "org.freedesktop.DBus", "NameHasOwner", GLib.Variant("(s)", (name,))
        ).unpack()
        if bool(has_owner) == expected_owned:
            return True
        time.sleep(0.02)
    return False

def get_owner(conn, name):
    try:
        (owner,) = dbus_call(
            conn, "org.freedesktop.DBus", "/org/freedesktop/DBus",
            "org.freedesktop.DBus", "GetNameOwner", GLib.Variant("(s)", (name,))
        ).unpack()
        return owner
    except GLib.Error:
        return None

def read_voluntary_ctxt(pid):
    for line in Path(f"/proc/{pid}/status").read_text().splitlines():
        if line.startswith("voluntary_ctxt_switches:"):
            return int(line.split()[1])
    return -1

def read_mock_cmds(log_path):
    if not log_path.exists():
        return []
    return [l for l in log_path.read_text().splitlines() if l]

def wait_mock_cmds(log_path, expected, timeout=3.0):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        cmds = read_mock_cmds(log_path)
        if cmds == expected:
            return cmds
        time.sleep(0.02)
    return read_mock_cmds(log_path)

# Mock helper that records every stdin line and exits on EOF or crash trigger
mock_bin = TMP / "mock-wl-inhibit.py"
mock_log = TMP / "mock-wl.log"
crash_once_flag = TMP / "crash-once.flag"
mock_bin.write_text(f'''#!/usr/bin/python3
import os, sys
from pathlib import Path
log = Path({str(mock_log)!r})
flag = Path({str(crash_once_flag)!r})
for line in sys.stdin:
    cmd = line.strip()
    if cmd:
        with log.open("a") as f:
            f.write(cmd + "\\n")
            f.flush()
    if flag.exists():
        flag.unlink()
        sys.exit(42)
sys.exit(0)
''')
mock_bin.chmod(0o755)

ctrl = make_conn()

# Test 9 first: D-Bus queuing & seamless handoff when another owner holds org.freedesktop.ScreenSaver
old_owner_conn = make_conn()
(req_res,) = dbus_call(
    old_owner_conn, "org.freedesktop.DBus", "/org/freedesktop/DBus",
    "org.freedesktop.DBus", "RequestName",
    GLib.Variant("(su)", ("org.freedesktop.ScreenSaver", 0))
).unpack()
check(req_res == 1, "simulated screensaver.py acquired org.freedesktop.ScreenSaver first", f"res={req_res}")

env = dict(
    os.environ,
    OMARCHY_WL_INHIBIT_BIN=str(mock_bin),
    OMARCHY_WL_INHIBIT_RETRY_SEC="0.15",
)
daemon = subprocess.Popen([DAEMON_BIN], env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
try:
    time.sleep(0.25)
    check(daemon.poll() is None, "daemon stays alive and queued while previous owner holds ScreenSaver")
    check(
        get_owner(ctrl, "org.freedesktop.ScreenSaver") == old_owner_conn.get_unique_name(),
        "previous owner still holds ScreenSaver prior to exit",
    )

    # Disconnect old owner (simulating omarchy-shell restart)
    old_owner_conn.close_sync(None)
    deadline = time.monotonic() + 3.0
    new_owner = None
    while time.monotonic() < deadline:
        new_owner = get_owner(ctrl, "org.freedesktop.ScreenSaver")
        if new_owner and new_owner != old_owner_conn.get_unique_name():
            break
        time.sleep(0.02)
    check(
        bool(new_owner) and new_owner != old_owner_conn.get_unique_name(),
        "daemon seamlessly acquires org.freedesktop.ScreenSaver when previous owner exits",
        f"new_owner={new_owner}",
    )

    # Test 2: org.freedesktop.PowerManagement stays unowned
    (pm_owned,) = dbus_call(
        ctrl, "org.freedesktop.DBus", "/org/freedesktop/DBus",
        "org.freedesktop.DBus", "NameHasOwner",
        GLib.Variant("(s)", ("org.freedesktop.PowerManagement",))
    ).unpack()
    check(not pm_owned, "org.freedesktop.PowerManagement stays unowned")

    # Subscribe to Changed signal on org.omarchy.ScreenSaverInhibit
    changed_events = []
    def on_changed(_conn, _sender, _path, _iface, _sig, params):
        changed_events.append(json.loads(params.unpack()[0]))

    sub_id = ctrl.signal_subscribe(
        "org.freedesktop.ScreenSaver",
        "org.omarchy.ScreenSaverInhibit",
        "Changed",
        "/org/omarchy/ScreenSaverInhibit",
        None,
        Gio.DBusSignalFlags.NONE,
        on_changed,
    )

    def pump_events(duration=0.08):
        ctx = GLib.MainContext.default()
        end = time.monotonic() + duration
        while time.monotonic() < end:
            while ctx.iteration(False):
                pass
            time.sleep(0.01)

    def get_inhibitors():
        (s,) = dbus_call(
            ctrl, "org.freedesktop.ScreenSaver", "/org/omarchy/ScreenSaverInhibit",
            "org.omarchy.ScreenSaverInhibit", "GetInhibitors"
        ).unpack()
        return json.loads(s)

    check(get_inhibitors() == {"inhibitors": []}, "initial GetInhibitors() is empty")
    check(read_mock_cmds(mock_log) == [], "mock helper not triggered while 0 inhibits")

    # Test 1 & 6 & 7: Inhibit/UnInhibit on BOTH /org/freedesktop/ScreenSaver and /ScreenSaver
    c1 = make_conn()
    c2 = make_conn()

    (cookie1,) = dbus_call(
        c1, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
        "org.freedesktop.ScreenSaver", "Inhibit",
        GLib.Variant("(ss)", ("chromium", "Playing Kick video"))
    ).unpack()
    check(1 <= cookie1 <= 0x7FFFFFFF, "Inhibit on /org/freedesktop/ScreenSaver returns nonzero uint32 cookie", str(cookie1))
    cmds = wait_mock_cmds(mock_log, ["1"])
    check(cmds == ["1"], "mock helper received '1' on 0->1 transition", str(cmds))

    (cookie2,) = dbus_call(
        c2, "org.freedesktop.ScreenSaver", "/ScreenSaver",
        "org.freedesktop.ScreenSaver", "Inhibit",
        GLib.Variant("(ss)", ("firefox", "Playing YouTube video"))
    ).unpack()
    check(1 <= cookie2 <= 0x7FFFFFFF and cookie2 != cookie1, "Inhibit on /ScreenSaver returns distinct nonzero cookie", str(cookie2))
    time.sleep(0.1)
    check(read_mock_cmds(mock_log) == ["1"], "mock helper receives nothing extra on 1->2 transition", str(read_mock_cmds(mock_log)))

    st = get_inhibitors()
    check(
        len(st["inhibitors"]) == 2
        and {"app": "chromium", "reason": "Playing Kick video"} in st["inhibitors"]
        and {"app": "firefox", "reason": "Playing YouTube video"} in st["inhibitors"],
        "GetInhibitors() accurately reports both active inhibits",
        str(st),
    )

    # Test 3: Cross-client UnInhibit rejected
    dbus_call(
        c2, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
        "org.freedesktop.ScreenSaver", "UnInhibit",
        GLib.Variant("(u)", (cookie1,))
    )
    st_after_cross = get_inhibitors()
    check(len(st_after_cross["inhibitors"]) == 2, "cross-client UnInhibit rejected (cookie1 preserved)", str(st_after_cross))

    # Release cookie1 from rightful owner c1 (2->1: no extra command to helper)
    dbus_call(
        c1, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
        "org.freedesktop.ScreenSaver", "UnInhibit",
        GLib.Variant("(u)", (cookie1,))
    )
    time.sleep(0.1)
    check(read_mock_cmds(mock_log) == ["1"], "mock helper receives nothing extra on 2->1 transition", str(read_mock_cmds(mock_log)))
    check(len(get_inhibitors()["inhibitors"]) == 1, "UnInhibit removes rightful owner's cookie")

    # Release cookie2 from c2 (1->0: sends '0')
    dbus_call(
        c2, "org.freedesktop.ScreenSaver", "/ScreenSaver",
        "org.freedesktop.ScreenSaver", "UnInhibit",
        GLib.Variant("(u)", (cookie2,))
    )
    cmds = wait_mock_cmds(mock_log, ["1", "0"])
    check(cmds == ["1", "0"], "mock helper received '0' on 1->0 transition", str(cmds))
    check(get_inhibitors() == {"inhibitors": []}, "GetInhibitors() empty after all released")

    pump_events(0.15)
    check(
        len(changed_events) == 4
        and len(changed_events[0]["inhibitors"]) == 1
        and len(changed_events[1]["inhibitors"]) == 2
        and len(changed_events[2]["inhibitors"]) == 1
        and len(changed_events[3]["inhibitors"]) == 0,
        "Changed(s) signal emitted on every state transition with exact JSON",
        str(changed_events),
    )

    # Test 5: Zero wakeups on unrelated D-Bus client joins/leaves
    time.sleep(0.1)
    v_before = read_voluntary_ctxt(daemon.pid)
    for _ in range(25):
        tmp_c = make_conn()
        tmp_c.close_sync(None)
    time.sleep(0.15)
    v_after = read_voluntary_ctxt(daemon.pid)
    check(
        v_before >= 0 and v_after == v_before,
        "zero daemon wakeups on 25 unrelated D-Bus client joins/leaves",
        f"voluntary_ctxt_switches before={v_before} after={v_after}",
    )

    # Test 4: MPRIS well-known name drop preserves inhibit; client disconnect reaps inhibits & sends '0'
    c3 = make_conn()
    dbus_call(
        c3, "org.freedesktop.DBus", "/org/freedesktop/DBus",
        "org.freedesktop.DBus", "RequestName",
        GLib.Variant("(su)", ("org.mpris.MediaPlayer2.testplayer", 0))
    )
    (cookie3a,) = dbus_call(
        c3, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
        "org.freedesktop.ScreenSaver", "Inhibit",
        GLib.Variant("(ss)", ("FloWatch", "Live stream"))
    ).unpack()
    (cookie3b,) = dbus_call(
        c3, "org.freedesktop.ScreenSaver", "/ScreenSaver",
        "org.freedesktop.ScreenSaver", "Inhibit",
        GLib.Variant("(ss)", ("FloWatch", "Secondary"))
    ).unpack()
    cmds = wait_mock_cmds(mock_log, ["1", "0", "1"])
    check(cmds == ["1", "0", "1"], "mock helper received '1' for c3 inhibits", str(cmds))

    # Drop well-known MPRIS name while keeping connection open
    dbus_call(
        c3, "org.freedesktop.DBus", "/org/freedesktop/DBus",
        "org.freedesktop.DBus", "ReleaseName",
        GLib.Variant("(s)", ("org.mpris.MediaPlayer2.testplayer",))
    )
    time.sleep(0.15)
    check(
        len(get_inhibitors()["inhibitors"]) == 2 and read_mock_cmds(mock_log) == ["1", "0", "1"],
        "dropping well-known MPRIS name preserves active inhibits",
        str(get_inhibitors()),
    )

    # Now disconnect c3 without UnInhibit -> daemon must reap both cookies and send '0'
    c3.close_sync(None)
    cmds = wait_mock_cmds(mock_log, ["1", "0", "1", "0"])
    check(cmds == ["1", "0", "1", "0"], "client disconnect reaps inhibits and sends '0' to helper", str(cmds))
    check(get_inhibitors() == {"inhibitors": []}, "all cookies from vanished client reaped")

    # Test 3b: MAX_TEXT truncation & MAX_INHIBITORS (256) enforcement
    c_bulk = make_conn()
    long_str = "A" * 5000
    (first_bulk,) = dbus_call(
        c_bulk, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
        "org.freedesktop.ScreenSaver", "Inhibit",
        GLib.Variant("(ss)", (long_str, long_str))
    ).unpack()
    st_long = get_inhibitors()["inhibitors"][0]
    check(
        len(st_long["app"]) == 4096 and len(st_long["reason"]) == 4096,
        "MAX_TEXT (4096) truncation enforced on app and reason",
        f"app={len(st_long['app'])} reason={len(st_long['reason'])}",
    )

    for idx in range(255):
        dbus_call(
            c_bulk, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
            "org.freedesktop.ScreenSaver", "Inhibit",
            GLib.Variant("(ss)", (f"app{idx}", "r"))
        )
    check(len(get_inhibitors()["inhibitors"]) == 256, "256 simultaneous inhibits allowed")

    got_limit_err = False
    try:
        dbus_call(
            c_bulk, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
            "org.freedesktop.ScreenSaver", "Inhibit",
            GLib.Variant("(ss)", ("overflow", "r"))
        )
    except GLib.Error as exc:
        got_limit_err = "LimitsExceeded" in str(exc)
    check(got_limit_err, "257th inhibit rejected with org.freedesktop.DBus.Error.LimitsExceeded")

    c_bulk.close_sync(None)
    cmds = wait_mock_cmds(mock_log, ["1", "0", "1", "0", "1", "0"])
    check(cmds == ["1", "0", "1", "0", "1", "0"], "disconnecting bulk client reaps all 256 inhibits and sends '0'", str(cmds))

    # Test 8: Bounded retry when helper exits unexpectedly while inhibited
    crash_once_flag.write_text("1")
    c_retry = make_conn()
    dbus_call(
        c_retry, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
        "org.freedesktop.ScreenSaver", "Inhibit",
        GLib.Variant("(ss)", ("retry-app", "testing helper crash recovery"))
    )
    # Helper receives '1', crashes once, daemon retries after 0.15s and sends '1' again
    cmds = wait_mock_cmds(mock_log, ["1", "0", "1", "0", "1", "0", "1", "1"], timeout=3.0)
    check(
        cmds == ["1", "0", "1", "0", "1", "0", "1", "1"],
        "helper crash while inhibited triggers bounded retry and re-sends '1'",
        str(cmds),
    )

    # Test 10: Clean exit on SIGTERM sends '0' and exits 0
    daemon.send_signal(signal.SIGTERM)
    rc = daemon.wait(timeout=4)
    check(rc == 0, "daemon exits 0 cleanly on SIGTERM", f"rc={rc}")
    cmds_final = read_mock_cmds(mock_log)
    check(
        cmds_final == ["1", "0", "1", "0", "1", "0", "1", "1", "0"],
        "SIGTERM cleanly sends final '0' to helper before exit",
        str(cmds_final),
    )
    c_retry.close_sync(None)
    c1.close_sync(None)
    c2.close_sync(None)
    ctrl.signal_unsubscribe(sub_id)
finally:
    if daemon.poll() is None:
        daemon.terminate()
        daemon.wait(timeout=3)

# Test 11: OMARCHY_WL_INHIBIT_BIN=none skips spawning helper
env_none = dict(os.environ, OMARCHY_WL_INHIBIT_BIN="none")
d_none = subprocess.Popen([DAEMON_BIN], env=env_none, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
try:
    check(wait_for_owner(ctrl, "org.freedesktop.ScreenSaver", True), "OMARCHY_WL_INHIBIT_BIN=none owns ScreenSaver")
    cn = make_conn()
    (ck,) = dbus_call(
        cn, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
        "org.freedesktop.ScreenSaver", "Inhibit",
        GLib.Variant("(ss)", ("none-test", "testing none mode"))
    ).unpack()
    check(1 <= ck <= 0x7FFFFFFF, "OMARCHY_WL_INHIBIT_BIN=none handles Inhibit cleanly")
    dbus_call(
        cn, "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
        "org.freedesktop.ScreenSaver", "UnInhibit",
        GLib.Variant("(u)", (ck,))
    )
    cn.close_sync(None)
    d_none.send_signal(signal.SIGTERM)
    rc_n = d_none.wait(timeout=3)
    check(rc_n == 0, "OMARCHY_WL_INHIBIT_BIN=none exits 0 cleanly on SIGTERM", f"rc={rc_n}")
finally:
    if d_none.poll() is None:
        d_none.terminate()
        d_none.wait(timeout=3)

ctrl.close_sync(None)
print(f"DBUS_TEST_SUMMARY: {PASS} passed, {FAIL} failed")
sys.exit(0 if FAIL == 0 else 1)
"""


def main() -> int:
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        d18 = tmp / "p18"
        d19 = tmp / "p19"
        d18.mkdir()
        d19.mkdir()
        subprocess.run(["bsdtar", "-xf", str(PKG_18), "-C", str(d18)], check=True)
        subprocess.run(["bsdtar", "-xf", str(PKG_19), "-C", str(d19)], check=True)

        # 1. Exact diff vs 1.0.0-18
        e18 = set(list_entries(PKG_18))
        e19 = set(list_entries(PKG_19))
        check(
            e19 == e18,
            "bsdtar -tf entry list is identical to 1.0.0-18 (0 unexpected files)",
            f"added={sorted(e19 - e18)} removed={sorted(e18 - e19)}",
        )

        f18 = list_files(PKG_18)
        allowed_changed = {
            "usr/bin/j604-camerad",
            "etc/j604-camerad.conf",
            "usr/libexec/omarchy-j604-wl-inhibit",
        }
        changed = [
            rel for rel in sorted(f18)
            if rel not in allowed_changed and file_sig(d18, rel) != file_sig(d19, rel)
        ]
        check(
            len(changed) == 0,
            f"100% of {len(f18) - len(allowed_changed)} untouched files/symlinks/modes from 1.0.0-18 are byte-identical",
            str(changed),
        )

        # Check j604-camerad ELF + /etc/j604-camerad.conf
        cam19 = d19 / "usr/bin/j604-camerad"
        conf19 = d19 / "etc/j604-camerad.conf"
        conf18 = d18 / "etc/j604-camerad.conf"
        cam19_bytes = cam19.read_bytes()
        check(
            cam19.is_file() and stat.S_IMODE(cam19.stat().st_mode) == 0o755 and cam19_bytes[:4] == b"\x7fELF",
            "usr/bin/j604-camerad ELF binary present with mode 0755",
        )
        check(
            b"sample_mitchell" in cam19_bytes
            and b"sample_catmull" in cam19_bytes
            and b"u_prev_tex" in cam19_bytes
            and b"u_main_denoise" in cam19_bytes
            and b"u_main_gamma" in cam19_bytes
            and b"u_main_black_floor" in cam19_bytes
            and b"u_main_hist_valid" in cam19_bytes,
            "j604-camerad binary embeds Mitchell-Netravali, Catmull-Rom, temporal denoiser, and tone-curve shaders",
        )
        conf_text = conf19.read_text()
        check(
            stat.S_IMODE(conf19.stat().st_mode) == 0o644
            and "main_fov_deg = 68.0" in conf_text
            and "main_pitch_deg = 0.0" in conf_text
            and "main_denoise = 0.65" in conf_text
            and "main_gamma = 1.15" in conf_text
            and "main_black_floor = 0.03" in conf_text
            and "main_k1 = 0.0" in conf_text
            and "preset0" in conf_text
            and "3040x2880" in conf_text,
            "etc/j604-camerad.conf (0644) documents main_fov_deg=68.0, main_pitch_deg=0.0, main_denoise=0.65, main_gamma=1.15, main_black_floor=0.03, main_k1=0.0, 3040x2880 + preset0",
        )

        # Verify j604-camerad --self-test with packaged 19 conf, legacy 18 conf (backup= upgrade), fov=0, and clamped values
        r_st19 = subprocess.run([str(cam19), "--self-test", "-c", str(conf19)], capture_output=True, text=True)
        check(
            r_st19.returncode == 0
            and "self-test PASS:" in r_st19.stderr
            and "main_fov=68.0 main_pitch=0.0 main_denoise=0.65 main_gamma=1.15 main_black_floor=0.030" in r_st19.stderr
            and "warning:" not in r_st19.stderr,
            "j604-camerad --self-test PASS with pkg-19 conf (defaults active, 0 warnings)",
            r_st19.stderr.strip(),
        )

        r_st18 = subprocess.run([str(cam19), "--self-test", "-c", str(conf18)], capture_output=True, text=True)
        check(
            r_st18.returncode == 0
            and "self-test PASS:" in r_st18.stderr
            and "main_fov=68.0 main_pitch=0.0 main_denoise=0.65 main_gamma=1.15 main_black_floor=0.030" in r_st18.stderr
            and "warning:" not in r_st18.stderr,
            "j604-camerad --self-test PASS with legacy pkg-18 backup conf (clean default upgrade, 0 warnings)",
            r_st18.stderr.strip(),
        )

        conf_fov0 = tmp / "fov0.conf"
        conf_fov0.write_text("main_fov_deg = 0.0\nmain_pitch_deg = 0.0\nmain_denoise = 0.0\nmain_gamma = 1.0\nmain_black_floor = 0.0\n")
        r_fov0 = subprocess.run([str(cam19), "--self-test", "-c", str(conf_fov0)], capture_output=True, text=True)
        check(
            r_fov0.returncode == 0
            and "main_fov=0.0 main_pitch=0.0 main_denoise=0.00 main_gamma=1.00 main_black_floor=0.000" in r_fov0.stderr,
            "j604-camerad accepts main_fov_deg=0.0 and neutral denoise/gamma/black_floor disable settings",
            r_fov0.stderr.strip(),
        )

        conf_clamp_hi = tmp / "clamp_hi.conf"
        conf_clamp_hi.write_text("main_fov_deg = 120.0\nmain_pitch_deg = -25.0\nmain_denoise = 1.50\nmain_gamma = 2.50\nmain_black_floor = 0.50\n")
        r_clamp_hi = subprocess.run([str(cam19), "--self-test", "-c", str(conf_clamp_hi)], capture_output=True, text=True)
        check(
            r_clamp_hi.returncode == 0
            and "main_fov=105.0 main_pitch=-20.0 main_denoise=0.85 main_gamma=1.60 main_black_floor=0.120" in r_clamp_hi.stderr,
            "j604-camerad clamps upper bounds (fov=105, pitch=-20, denoise=0.85, gamma=1.60, black_floor=0.120)",
            r_clamp_hi.stderr.strip(),
        )

        conf_clamp_lo = tmp / "clamp_lo.conf"
        conf_clamp_lo.write_text("main_denoise = -0.25\nmain_gamma = 0.20\nmain_black_floor = -0.10\n")
        r_clamp_lo = subprocess.run([str(cam19), "--self-test", "-c", str(conf_clamp_lo)], capture_output=True, text=True)
        check(
            r_clamp_lo.returncode == 0
            and "main_denoise=0.00 main_gamma=0.70 main_black_floor=0.000" in r_clamp_lo.stderr,
            "j604-camerad clamps lower bounds (denoise=0.00, gamma=0.70, black_floor=0.000)",
            r_clamp_lo.stderr.strip(),
        )

        # Modes & symlink checks
        wl_bin = d19 / "usr/libexec/omarchy-j604-wl-inhibit"
        daemon_bin = d19 / "usr/libexec/omarchy-j604-screensaver-inhibit"
        svc_file = d19 / "usr/lib/systemd/user/omarchy-j604-screensaver-inhibit.service"
        svc_link = d19 / "usr/lib/systemd/user/graphical-session.target.wants/omarchy-j604-screensaver-inhibit.service"

        check(stat.S_IMODE(wl_bin.stat().st_mode) == 0o755 and wl_bin.read_bytes()[:4] == b"\x7fELF", "omarchy-j604-wl-inhibit is 0755 ELF")
        r_readelf = subprocess.run(["readelf", "-d", str(wl_bin)], capture_output=True, text=True, check=True)
        check("libwayland-client.so.0" in r_readelf.stdout, "omarchy-j604-wl-inhibit links libwayland-client.so.0")

        check(stat.S_IMODE(daemon_bin.stat().st_mode) == 0o755, "omarchy-j604-screensaver-inhibit mode is 0755")
        r_py = subprocess.run(["python3", "-m", "py_compile", str(daemon_bin)], capture_output=True, text=True)
        check(r_py.returncode == 0, "omarchy-j604-screensaver-inhibit passes py_compile", r_py.stderr)

        check(stat.S_IMODE(svc_file.stat().st_mode) == 0o644, "omarchy-j604-screensaver-inhibit.service mode is 0644 (non-executable)")
        check(
            os.path.islink(svc_link) and os.readlink(svc_link) == "../omarchy-j604-screensaver-inhibit.service",
            "graphical-session.target.wants symlink points to ../omarchy-j604-screensaver-inhibit.service",
        )

        pyc = [e for e in e19 if e.endswith(".pyc") or "__pycache__" in e]
        check(len(pyc) == 0, "0 .pyc or __pycache__ entries in 1.0.0-19", str(pyc))

        # .PKGINFO & .INSTALL checks
        pkginfo = (d19 / ".PKGINFO").read_text()
        check("pkgver = 1.0.0-19" in pkginfo, ".PKGINFO has pkgver = 1.0.0-19")
        check("backup = etc/j604-camerad.conf" in pkginfo, ".PKGINFO preserves backup = etc/j604-camerad.conf")
        check("depend = wayland" in pkginfo and "depend = python-gobject" in pkginfo, ".PKGINFO depends include wayland and python-gobject")

        r_inst = subprocess.run(["bash", "-n", str(d19 / ".INSTALL")], capture_output=True, text=True)
        check(r_inst.returncode == 0, ".INSTALL passes bash -n", r_inst.stderr)

        # 2. Wayland helper tests against real libwayland-server mock
        run_wl_helper_tests(wl_bin, tmp)

        # 3. Private dbus-run-session daemon tests
        dbus_script = tmp / "test_dbus.py"
        dbus_script.write_text(DBUS_TEST_SCRIPT)
        dbus_tmp = tmp / "dbus_work"
        dbus_tmp.mkdir()
        r_dbus = subprocess.run(
            ["dbus-run-session", "--", "python3", str(dbus_script), str(daemon_bin), str(dbus_tmp)],
            capture_output=True,
            text=True,
            timeout=60,
        )
        print(r_dbus.stdout, end="")
        if r_dbus.stderr:
            print(r_dbus.stderr, end="", file=sys.stderr)
        check(r_dbus.returncode == 0, "private dbus-run-session test suite passed", f"rc={r_dbus.returncode}")

    print(f"\nPKG-19 VERIFY SUMMARY: {PASS} passed, {FAIL} failed")
    return 0 if FAIL == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
