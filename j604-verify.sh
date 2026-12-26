#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# J604 (MacBook Pro 14", M4 / T8132) live installation & carry audit.
# Read-only: checks every carried package, firmware blob, kernel parameter,
# service, audio/camera/GPU/AVD/ProRes/ANE/display/sleep subsystem, and
# update-safety hook.

set -u

PASS=0
WARN=0
FAIL=0

ok()   { printf '  [PASS] %s\n' "$*"; PASS=$((PASS + 1)); }
warn() { printf '  [WARN] %s\n' "$*"; WARN=$((WARN + 1)); }
fail() { printf '  [FAIL] %s\n' "$*"; FAIL=$((FAIL + 1)); }
hdr()  { printf '\n=== %s ===\n' "$*"; }

# Resolve real user home even under sudo
REAL_USER="${SUDO_USER:-$USER}"
REAL_HOME="$(getent passwd "$REAL_USER" 2>/dev/null | cut -d: -f6 || echo "$HOME")"
REAL_UID="$(id -u "$REAL_USER" 2>/dev/null || true)"

run_as_user() {
  if [[ "$(id -un 2>/dev/null || true)" == "$REAL_USER" ]]; then
    "$@"
  else
    sudo -u "$REAL_USER" "$@"
  fi
}

smallest_core_capacity() {
  local file capacity smallest=1024
  for file in /sys/devices/system/cpu/cpu[0-9]*/cpu_capacity; do
    [[ -r "$file" ]] || continue
    capacity="$(<"$file")"
    if [[ "$capacity" =~ ^[0-9]{1,4}$ ]] && (( 10#$capacity > 0 && 10#$capacity < smallest )); then
      smallest=$(( 10#$capacity ))
    fi
  done
  echo "$(( smallest < 768 ? smallest : 768 ))"
}

get_uclamp_min() {
  local pid="$1"
  uclampset -p "$pid" 2>/dev/null | awk '{for(i=1;i<=NF;i++) if ($i=="min:") {print $(i+1); exit}}' || true
}

extract_mon_field() {
  local block="$1" key="$2"
  printf '%s\n' "$block" | awk -v k="$key" '
    {
      if (match($0, "(^|[^[:alnum:]_])" k ":[[:space:]]*[^[:space:],]+")) {
        s = substr($0, RSTART, RLENGTH)
        sub("^.*" k ":[[:space:]]*", "", s)
        gsub(/\r/, "", s)
        print s
        exit
      }
    }
  '
}

# Capture current-boot kernel log once for log-based invariant checks
KLOG="$(journalctl -b -k --no-pager 2>/dev/null || dmesg 2>/dev/null || true)"

hdr "1. Hardware, Kernel, Sleep & Power"
compat="$(tr '\0' ' ' < /proc/device-tree/compatible 2>/dev/null || true)"
if [[ "$compat" == *apple,j604* ]]; then
  ok "Hardware compatible: apple,j604"
else
  fail "Unexpected hardware compatible: ${compat:-unknown}"
fi

kver="$(uname -r)"
inst_kver="$(pacman -Q linux-aurora 2>/dev/null | awk '{print $2}' || true)"
inst_krel="${inst_kver##*-}"
if [[ -n "$inst_krel" && "$inst_krel" =~ ^1\.[0-9]{4,}$ && "$kver" == *"$inst_krel"* ]]; then
  ok "Running J604 kernel: $kver (matches installed linux-aurora $inst_kver)"
elif [[ "$kver" =~ -1\.17[0-9]{2}- ]]; then
  if [[ -n "$inst_kver" && "$kver" != *"$inst_krel"* ]]; then
    fail "Running J604 kernel $kver does not match installed linux-aurora $inst_kver (reboot required)"
  else
    ok "Running J604 kernel: $kver"
  fi
else
  fail "Not running carried J604 kernel (running: $kver, installed: ${inst_kver:-none})"
fi

mlvnr_param="/sys/module/apple_isp/parameters/ane_mlvnr"
if [[ -r "$mlvnr_param" ]]; then
  mlvnr_val="$(cat "$mlvnr_param" 2>/dev/null || echo MISSING)"
  if [[ "$mlvnr_val" == "Y" ]]; then
    ok "Camera ANE MLVNR parameter ($mlvnr_param = $mlvnr_val)"
  else
    fail "Camera ANE MLVNR parameter ($mlvnr_param = $mlvnr_val, expected Y)"
  fi
elif [[ -d /sys/module/apple_isp ]]; then
  mlvnr_linked=0
  if [[ -e /sys/module/ane_t6021/holders/apple_isp ]]; then
    mlvnr_linked=1
  elif command -v lsmod >/dev/null 2>&1 && lsmod 2>/dev/null | awk '$1 == "ane_t6021" && $4 ~ /(^|,)apple_isp(,|$)/ { found=1 } END { exit !found }'; then
    mlvnr_linked=1
  fi
  mlvnr_afpp=""
  for p in /lib/firmware/vendor/apple/ispane-j604.afpp /lib/firmware/apple/ispane-j604.afpp; do
    if [[ -f "$p" ]]; then
      mlvnr_afpp="$p"
      break
    fi
  done
  if [[ "$mlvnr_linked" -eq 1 && -n "$mlvnr_afpp" ]]; then
    ok "Camera ANE MLVNR unconditional on T8132 (apple_isp -> ane_t6021 linked, $mlvnr_afpp present)"
  elif [[ "$mlvnr_linked" -eq 0 ]]; then
    fail "Camera ANE MLVNR inactive (apple_isp loaded without ane_mlvnr param and not holding ane_t6021 ref)"
  else
    fail "Camera ANE MLVNR model missing (apple_isp -> ane_t6021 linked, but ispane-j604.afpp not found)"
  fi
else
  fail "Camera ANE MLVNR check failed (/sys/module/apple_isp not loaded)"
fi

sdo_path="/sys/module/appledrm/parameters/shutdown_display_off"
sdo_val="$(cat "$sdo_path" 2>/dev/null || echo MISSING)"
if [[ "$sdo_val" == "Y" ]]; then
  ok "Clean shutdown display-off parameter ($sdo_path = $sdo_val)"
else
  fail "Clean shutdown display-off parameter ($sdo_path = $sdo_val, expected Y)"
fi

mem_sleep="$(cat /sys/power/mem_sleep 2>/dev/null || echo MISSING)"
if [[ "$mem_sleep" == *"[deep]"* ]]; then
  ok "Deep sleep default enabled: $mem_sleep"
else
  fail "Deep sleep not default: $mem_sleep"
fi

if [[ -n "$KLOG" ]]; then
  d3_cnt="$(printf '%s\n' "$KLOG" | grep -ci 'brcmf_pcie_pm_enter_D3' || true)"
  s2i_cnt="$(printf '%s\n' "$KLOG" | grep -ciE 'falling back to s2idle|s2idle fallback|PM: suspend entry \(s2idle\)' || true)"
  serr_cnt="$(printf '%s\n' "$KLOG" | grep -ciE '\bSError\b' || true)"
  pcie_cnt="$(printf '%s\n' "$KLOG" | grep -ciE 'pcieport.*inaccessible|not accessible after resume|PCIe.*inaccessible' || true)"
  if [[ "$d3_cnt" -eq 0 && "$s2i_cnt" -eq 0 && "$serr_cnt" -eq 0 && "$pcie_cnt" -eq 0 ]]; then
    ok "Kernel sleep/PCIe log clean (0 brcmf D3 timeouts, 0 s2idle fallbacks, 0 SError, 0 pcieport inaccessible)"
  else
    fail "Kernel sleep/PCIe errors in journalctl -b -k (brcmf_D3=$d3_cnt, s2idle_fallback=$s2i_cnt, SError=$serr_cnt, pcieport_inaccessible=$pcie_cnt)"
  fi

  unk_all="$(printf '%s\n' "$KLOG" | grep -i 'unknown parameter' || true)"
  unk_real="$(printf '%s\n' "$unk_all" | grep -viE "appledrm: unknown parameter 'show_notch'|apple_sep: unknown parameter '(xart_writes|provision_keybag)'" || true)"
  if [[ -z "$unk_all" ]]; then
    ok "Zero unknown kernel module parameter warnings in current boot"
  elif [[ -z "$unk_real" ]]; then
    unk_cnt="$(printf '%s\n' "$unk_all" | wc -l | tr -d '[:space:]')"
    ok "Zero unexpected unknown kernel module parameter warnings ($unk_cnt benign legacy upstream param(s) ignored)"
  else
    unk_cnt="$(printf '%s\n' "$unk_real" | wc -l | tr -d '[:space:]')"
    unk_sample="$(printf '%s\n' "$unk_real" | head -n1)"
    fail "Found $unk_cnt unknown kernel module parameter warning(s) (first: $unk_sample)"
  fi

  ane_errs="$(printf '%s\n' "$KLOG" | grep -iE '(ane_t6021|apple[-_]ane).*(error|fail|timeout|fault|wedged)' | grep -v 'H16 CE state/error 0 0' || true)"
  if [[ -z "$ane_errs" ]]; then
    ok "Zero ANE errors in current boot kernel log"
  else
    ane_err_cnt="$(printf '%s\n' "$ane_errs" | wc -l | tr -d '[:space:]')"
    ane_sample="$(printf '%s\n' "$ane_errs" | head -n1)"
    fail "Found $ane_err_cnt ANE error(s) in kernel log (first: $ane_sample)"
  fi
else
  warn "Unable to read kernel log (journalctl -b -k / dmesg empty); skipping boot log error checks"
fi

radio_link_dir="/sys/bus/pci/devices/0000:01:00.0/link"
if [[ -d "$radio_link_dir" ]]; then
  radio_bad=()
  radio_vals=()
  for attr in clkpm l1_aspm l1_1_aspm l1_2_aspm; do
    val="$(tr -d '[:space:]' < "$radio_link_dir/$attr" 2>/dev/null || echo MISSING)"
    radio_vals+=("${attr}=${val}")
    if [[ "$val" != "1" ]]; then
      radio_bad+=("${attr}=${val}")
    fi
  done
  if [[ ${#radio_bad[@]} -eq 0 ]]; then
    ok "Radio PCIe ASPM + Clock PM enabled on 0000:01:00.0 (${radio_vals[*]})"
  else
    fail "Radio PCIe ASPM/Clock PM incomplete on 0000:01:00.0 (${radio_vals[*]}; expected all 1)"
  fi
else
  fail "Radio PCIe link sysfs directory missing: $radio_link_dir"
fi

thp_val="$(cat /sys/kernel/mm/transparent_hugepage/enabled 2>/dev/null || echo MISSING)"
if [[ "$thp_val" == *"[always]"* ]]; then
  ok "Transparent Huge Pages set to always ($thp_val)"
elif [[ "$thp_val" == *"[madvise]"* && -f /etc/tmpfiles.d/omarchy-thp.conf ]]; then
  ok "Transparent Huge Pages set to madvise via /etc/tmpfiles.d/omarchy-thp.conf ($thp_val)"
else
  fail "Transparent Huge Pages unexpected ($thp_val)"
fi

if [[ -e /dev/accel/accel0 ]]; then
  ok "ANE accelerator node present: /dev/accel/accel0"
else
  fail "ANE accelerator node missing: /dev/accel/accel0"
fi

g16_poll_cls="$(ps -eo cls=,comm= 2>/dev/null | awk '$2 == "aurora-g16-poll" {print $1; exit}' || true)"
if [[ "$g16_poll_cls" == "FF" ]]; then
  ok "aurora-g16-poll running under SCHED_FIFO (cls=$g16_poll_cls)"
else
  fail "aurora-g16-poll scheduling class is ${g16_poll_cls:-missing} (expected FF / SCHED_FIFO)"
fi

for gparam in g16_rt_poll g16_s2idle; do
  gp_path="/sys/module/aurora/parameters/$gparam"
  gp_val="$(tr -d '[:space:]' < "$gp_path" 2>/dev/null || echo MISSING)"
  if [[ "$gp_val" == "1" || "$gp_val" == "Y" ]]; then
    ok "Aurora GPU parameter $gparam = $gp_val"
  else
    fail "Aurora GPU parameter $gparam = $gp_val (expected 1)"
  fi
done

if [[ ! -e /sys/module/aurora/parameters/idle_replay_boost_drop ]]; then
  ok "Legacy aurora.idle_replay_boost_drop parameter absent"
else
  fail "Unexpected legacy parameter present: /sys/module/aurora/parameters/idle_replay_boost_drop"
fi

hdr "2. [j604] Repo & All Carried Packages"
repo_list="$(pacman-conf --repo-list 2>/dev/null || true)"
j604_pos="$(printf '%s\n' "$repo_list" | grep -nx 'j604' | head -n1 | cut -d: -f1 || true)"
om_pos="$(printf '%s\n' "$repo_list" | grep -nx 'omarchy' | head -n1 | cut -d: -f1 || true)"
if [[ -n "$j604_pos" && -n "$om_pos" && "$j604_pos" -lt "$om_pos" ]]; then
  ok "[j604] configured above [omarchy] in pacman repo order (pos $j604_pos < $om_pos)"
elif [[ -n "$j604_pos" ]]; then
  fail "[j604] is NOT above [omarchy] in pacman repo order (j604=$j604_pos, omarchy=${om_pos:-none})"
else
  fail "[j604] missing from active pacman configuration"
fi

hook_path="${REAL_HOME}/.config/omarchy/hooks/pre-refresh-pacman.d/10-j604.sh"
if [[ -x "$hook_path" ]]; then
  ok "Update-safe pre-refresh-pacman hook present: $hook_path"
else
  fail "Missing executable hook: $hook_path"
fi

total_j604=0
missing_j604=()
mismatch_j604=()
while read -r repo pkg ver rest; do
  [[ -z "${pkg:-}" ]] && continue
  total_j604=$((total_j604 + 1))
  inst="$(pacman -Q "$pkg" 2>/dev/null | awk '{print $2}' || true)"
  if [[ -z "$inst" ]]; then
    missing_j604+=("$pkg ($ver)")
  elif [[ "$inst" != "$ver" ]]; then
    mismatch_j604+=("$pkg: installed=$inst vs j604=$ver")
  fi
done < <(pacman -Sl j604 2>/dev/null)

if [[ "$total_j604" -gt 0 && ${#missing_j604[@]} -eq 0 && ${#mismatch_j604[@]} -eq 0 ]]; then
  ok "All $total_j604/$total_j604 [j604] packages installed at exact carried versions"
else
  if [[ "$total_j604" -eq 0 ]]; then
    fail "Could not read [j604] sync DB (run 'sudo pacman -Sy')"
  fi
  for m in "${missing_j604[@]}"; do fail "Missing [j604] package: $m"; done
  for m in "${mismatch_j604[@]}"; do fail "Version mismatch vs [j604]: $m"; done
fi

hdr "3. Camera Stack (ISP Firmware, ANE MLVNR, j604-camerad & Hinge)"
have_setfile=0
for p in /lib/firmware/vendor/apple/isp_2224_01XX.dat /lib/firmware/apple/isp_2224_01XX.dat; do
  if [[ -f "$p" ]]; then
    sz="$(stat -c '%s' "$p" 2>/dev/null || echo 0)"
    ok "H17 IMX958 ISP tuning setfile present: $p ($sz bytes)"
    have_setfile=1
    break
  fi
done
if [[ "$have_setfile" -eq 0 ]]; then
  fail "MISSING apple/isp_2224_01XX.dat (camera streams raw untuned sensor without color/noise calibration)"
fi

have_afpp=0
for p in /lib/firmware/vendor/apple/ispane-j604.afpp /lib/firmware/apple/ispane-j604.afpp; do
  if [[ -f "$p" ]]; then
    sz="$(stat -c '%s' "$p" 2>/dev/null || echo 0)"
    ok "Camera ANE MLVNR model present: $p ($sz bytes)"
    have_afpp=1
    break
  fi
done
if [[ "$have_afpp" -eq 0 ]]; then
  fail "MISSING apple/ispane-j604.afpp (ANE MLVNR neural denoiser disabled)"
fi

isp_dmesg="$(printf '%s\n' "$KLOG" | grep -i "apple-isp" || true)"
if [[ "$isp_dmesg" == *"streaming without sensor tuning"* ]]; then
  fail "dmesg reports: streaming without sensor tuning"
fi
if [[ "$isp_dmesg" == *"no ANE endpoint, no MLVNR"* ]]; then
  fail "dmesg reports: no ANE endpoint, no MLVNR"
fi

camd_state="$(systemctl is-active j604-camerad.service 2>/dev/null || true)"
if [[ "$camd_state" == "active" ]]; then
  ok "Service active: j604-camerad.service"
else
  fail "Service NOT active: j604-camerad.service (state=${camd_state:-unknown})"
fi

check_vcam_fmt() {
  local dev="$1" exp_wh="$2" label="$3"
  if [[ ! -c "$dev" ]]; then
    fail "Virtual camera device missing: $dev ($label)"
    return
  fi
  if command -v v4l2-ctl >/dev/null 2>&1; then
    local fmt wh cs
    fmt="$(v4l2-ctl -d "$dev" --get-fmt-video 2>/dev/null || true)"
    wh="$(printf '%s\n' "$fmt" | awk -F: '/Width\/Height/{gsub(/[[:space:]]/,"",$2); print $2; exit}')"
    cs="$(printf '%s\n' "$fmt" | awk -F: '/Colorspace/{sub(/^[[:space:]]+/,"",$2); print $2; exit}')"
    if [[ "$wh" == "$exp_wh" && "$cs" =~ Rec\.[[:space:]]*709 ]]; then
      ok "$label ($dev): ${wh} ${cs}"
    else
      fail "$label ($dev) format mismatch (got ${wh:-unknown} / ${cs:-unknown}; expected ${exp_wh} Rec. 709)"
    fi
  else
    warn "v4l2-ctl not installed; $dev exists but cannot verify ${exp_wh} Rec. 709 format"
  fi
}

check_vcam_fmt /dev/video20 "1920/1080" "MacBook Pro Camera"
check_vcam_fmt /dev/video21 "1920/1440" "Desk View Camera"

hinge_found=0
for iio in /sys/bus/iio/devices/iio:device*; do
  [[ -r "$iio/name" ]] || continue
  if [[ "$(tr -d '[:space:]' < "$iio/name" 2>/dev/null || true)" == "aop-sensors-las" ]]; then
    hinge_found=1
    hinge_file=""
    for hf in "$iio"/in_angl_raw "$iio"/in_angl*; do
      if [[ -r "$hf" ]]; then
        hinge_file="$hf"
        break
      fi
    done
    if [[ -n "$hinge_file" ]]; then
      hinge_val="$(tr -d '[:space:]' < "$hinge_file" 2>/dev/null || true)"
      if [[ "$hinge_val" =~ ^-?[0-9]+(\.[0-9]+)?$ ]]; then
        ok "Lid angle sensor (aop-sensors-las) readable: $hinge_file = $hinge_val"
      else
        fail "Lid angle sensor (aop-sensors-las) returned non-numeric value: ${hinge_val:-empty} ($hinge_file)"
      fi
    else
      fail "Lid angle sensor (aop-sensors-las) found at $iio but no readable in_angl* attribute"
    fi
    break
  fi
done
if [[ "$hinge_found" -eq 0 ]]; then
  fail "Lid angle sensor (aop-sensors-las) IIO device missing"
fi

hdr "4. Video Decode (AVD), ProRes, GPU & Audio Carries"
if [[ -f /usr/lib/firmware/apple/avd-fw-v5-t0.bin ]]; then
  ok "AVD v5 firmware present: /usr/lib/firmware/apple/avd-fw-v5-t0.bin"
else
  fail "Missing /usr/lib/firmware/apple/avd-fw-v5-t0.bin"
fi

if [[ -c /dev/video10 && -c /dev/video11 ]]; then
  ok "ProRes V4L2 nodes present: /dev/video10 and /dev/video11"
else
  fail "ProRes V4L2 nodes missing (video10=$([[ -c /dev/video10 ]] && echo ok || echo missing), video11=$([[ -c /dev/video11 ]] && echo ok || echo missing))"
fi

if [[ -f /usr/share/asahi-audio/j604/graph.json && -f /usr/share/asahi-audio/j604/mic.json && -f /usr/share/speakersafetyd/apple/j604.conf ]]; then
  ok "J604 speaker/mic DSP graphs & speakersafetyd thermal config present"
else
  fail "Missing J604 audio DSP or speakersafetyd config files"
fi

if [[ -f /usr/share/wireplumber/wireplumber.conf.d/asahi-audio-no-suspend.conf ]]; then
  ok "WirePlumber audio suspend drop-in present (/usr/share/wireplumber/wireplumber.conf.d/asahi-audio-no-suspend.conf)"
elif [[ -f /usr/share/wireplumber/wireplumber.conf.d/zz-j604-audio-suspend.conf ]]; then
  ok "WirePlumber 5s audio suspend drop-in present (zz-j604-audio-suspend.conf)"
else
  fail "Missing WirePlumber audio suspend drop-in (asahi-audio-no-suspend.conf)"
fi

if [[ -n "${REAL_USER:-}" && -n "${REAL_UID:-}" && -d "/run/user/$REAL_UID" ]] && command -v pactl >/dev/null 2>&1; then
  pw_sources="$(run_as_user env XDG_RUNTIME_DIR="/run/user/$REAL_UID" pactl list short sources 2>/dev/null || true)"
  pw_def_src="$(run_as_user env XDG_RUNTIME_DIR="/run/user/$REAL_UID" pactl get-default-source 2>/dev/null || true)"
  if printf '%s\n' "$pw_sources" | awk '{print $2}' | grep -Fxq 'effect_output.j604-mic' &&
     [[ "$pw_def_src" == "omarchy_asahi_mic" ]]; then
    dsp_vol_line="$(run_as_user env XDG_RUNTIME_DIR="/run/user/$REAL_UID" pactl get-source-volume effect_output.j604-mic 2>/dev/null | head -n1 || true)"
    dsp_raw="$(printf '%s\n' "$dsp_vol_line" | awk '{for(i=1;i<=NF;i++) if ($i ~ /^[0-9]+$/ && $(i+1) == "/") {print $i; exit}}')"
    if [[ -n "$dsp_raw" ]]; then
      dsp_vol="$(awk -v v="$dsp_raw" 'BEGIN {printf "%.2f", v / 65536.0}')"
      if awk -v v="$dsp_raw" 'BEGIN {exit !(v / 65536.0 >= 0.99)}'; then
        ok "Hidden DSP mic (effect_output.j604-mic) at unity volume ($dsp_vol)"
      else
        warn "Hidden DSP mic (effect_output.j604-mic) volume below unity ($dsp_vol < 0.99; expected 1.00)"
      fi
    else
      warn "Could not parse volume for effect_output.j604-mic (${dsp_vol_line:-empty})"
    fi
  fi
fi

hdr "5. System Services, Keep-Awake Lid, Tray, Sysctls & Drop-ins"
sys_failed="$(systemctl --failed --no-legend --plain 2>/dev/null | awk 'NF{print $1}' || true)"
if [[ -z "$sys_failed" ]]; then
  ok "Zero failed systemd system units"
else
  fail "Failed systemd system unit(s): $(printf '%s' "$sys_failed" | tr '\n' ' ')"
fi

if [[ -n "${REAL_USER:-}" && -n "${REAL_UID:-}" && -d "/run/user/$REAL_UID" ]]; then
  usr_failed="$(run_as_user env XDG_RUNTIME_DIR="/run/user/$REAL_UID" systemctl --user --failed --no-legend --plain 2>/dev/null | awk 'NF{print $1}' || true)"
  if [[ -z "$usr_failed" ]]; then
    ok "Zero failed systemd user units ($REAL_USER)"
  else
    fail "Failed systemd user unit(s) ($REAL_USER): $(printf '%s' "$usr_failed" | tr '\n' ' ')"
  fi
fi

exec_unit_warns="$(journalctl -b --no-pager -t systemd 2>/dev/null | grep -i 'Configuration file .* is marked executable' || true)"
exec_unit_real="$(printf '%s\n' "$exec_unit_warns" | grep -v 'macsmc-battery-charge-control-end-threshold\.' || true)"
if [[ -z "$exec_unit_warns" ]]; then
  ok "Zero systemd executable-unit warnings in current boot"
elif [[ -z "$exec_unit_real" ]]; then
  ew_cnt="$(printf '%s\n' "$exec_unit_warns" | wc -l | tr -d '[:space:]')"
  ok "Zero [j604] systemd executable-unit warnings ($ew_cnt upstream aurora-scripts unit(s) ignored)"
else
  ew_cnt="$(printf '%s\n' "$exec_unit_real" | wc -l | tr -d '[:space:]')"
  ew_first="$(printf '%s\n' "$exec_unit_real" | head -n1)"
  fail "Found $ew_cnt systemd executable-unit warning(s) (first: $ew_first)"
fi

for svc in speakersafetyd.service power-profiles-daemon.service omarchy-mac-truetone.service omarchy-mac-btrfs-discard.service omarchy-mac-powerprofiles-floor.service; do
  state="$(systemctl is-active "$svc" 2>/dev/null || true)"
  if [[ "$state" == "active" ]]; then
    ok "Service active: $svc"
  elif [[ "$svc" == "omarchy-mac-btrfs-discard.service" ]]; then
    # oneshot service with RemainAfterExit=no may show inactive(dead) with Result=success
    res="$(systemctl show -p Result --value "$svc" 2>/dev/null || true)"
    if [[ "$res" == "success" ]]; then
      ok "Oneshot service succeeded: $svc"
    else
      warn "Service state ($svc): $state (Result=$res)"
    fi
  else
    fail "Service NOT active: $svc (state=${state:-unknown})"
  fi
done

lid_svc_active=""
for lid_svc in omarchy-j604-stay-awake-lid.service omarchy-stay-awake-lid.service; do
  if [[ "$(systemctl is-active "$lid_svc" 2>/dev/null || true)" == "active" ]]; then
    lid_svc_active="system:$lid_svc"
    break
  fi
  if [[ -n "${REAL_USER:-}" && -n "${REAL_UID:-}" && -d "/run/user/$REAL_UID" ]]; then
    if [[ "$(run_as_user env XDG_RUNTIME_DIR="/run/user/$REAL_UID" systemctl --user is-active "$lid_svc" 2>/dev/null || true)" == "active" ]]; then
      lid_svc_active="user:$lid_svc"
      break
    fi
  fi
done
if [[ -n "$lid_svc_active" ]]; then
  ok "Keep-awake lid service active ($lid_svc_active)"
else
  fail "Keep-awake lid service NOT active (checked omarchy-j604-stay-awake-lid.service and omarchy-stay-awake-lid.service)"
fi

if [[ -n "${REAL_USER:-}" && -n "${REAL_UID:-}" && -d "/run/user/$REAL_UID" ]]; then
  for usvc in pipewire.service wireplumber.service omarchy-mac-brightness-auto.service omarchy-brightness-keyboard-auto.service omarchy-kbd-backlight-idle.service omarchy-j604-screensaver-inhibit.service omarchy-browser-prewarm.service; do
    ustate="$(run_as_user env XDG_RUNTIME_DIR="/run/user/$REAL_UID" systemctl --user is-active "$usvc" 2>/dev/null || true)"
    if [[ "$ustate" == "active" ]]; then
      ok "User service active: $usvc"
    else
      fail "User service NOT active: $usvc (state=${ustate:-unknown})"
    fi
  done

  if [[ -S "/run/user/$REAL_UID/bus" ]]; then
    sni_items=""
    sni_found=""
    if command -v busctl >/dev/null 2>&1; then
      sni_items="$(run_as_user env XDG_RUNTIME_DIR="/run/user/$REAL_UID" DBUS_SESSION_BUS_ADDRESS="unix:path=/run/user/$REAL_UID/bus" \
        busctl --user get-property org.kde.StatusNotifierWatcher /StatusNotifierWatcher org.kde.StatusNotifierWatcher RegisteredStatusNotifierItems 2>/dev/null || true)"
      if [[ "$sni_items" == *chrome_status_icon_1* ]]; then
        sni_found="chrome_status_icon_1"
      else
        while IFS= read -r entry; do
          [[ -z "$entry" ]] && continue
          sni_bus="${entry%%/*}"
          sni_path="/${entry#*/}"
          sni_id="$(run_as_user env XDG_RUNTIME_DIR="/run/user/$REAL_UID" DBUS_SESSION_BUS_ADDRESS="unix:path=/run/user/$REAL_UID/bus" \
            busctl --user get-property "$sni_bus" "$sni_path" org.kde.StatusNotifierItem Id 2>/dev/null || true)"
          if [[ "$sni_id" == *chrome_status_icon_1* ]]; then
            sni_found="${entry} (Id=chrome_status_icon_1)"
            break
          fi
        done < <(printf '%s\n' "$sni_items" | grep -oE '"[^"]+/[^"]+"' | tr -d '"')
      fi
    elif command -v gdbus >/dev/null 2>&1; then
      sni_items="$(run_as_user env XDG_RUNTIME_DIR="/run/user/$REAL_UID" DBUS_SESSION_BUS_ADDRESS="unix:path=/run/user/$REAL_UID/bus" \
        gdbus call --session --dest org.kde.StatusNotifierWatcher --object-path /StatusNotifierWatcher --method org.freedesktop.DBus.Properties.Get org.kde.StatusNotifierWatcher RegisteredStatusNotifierItems 2>/dev/null || true)"
      [[ "$sni_items" == *chrome_status_icon_1* ]] && sni_found="chrome_status_icon_1"
    fi
    if [[ -n "$sni_found" ]]; then
      ok "Browser prewarm tray icon registered in StatusNotifierWatcher ($sni_found)"
    else
      fail "Browser prewarm tray icon missing from StatusNotifierWatcher (expected chrome_status_icon_1; got: ${sni_items:-empty})"
    fi
  else
    warn "No user D-Bus session bus at /run/user/$REAL_UID/bus; skipping StatusNotifierWatcher check"
  fi
fi

cur_prof="$(powerprofilesctl get 2>/dev/null | tr -d '[:space:]' || true)"
exp_boost=""
exp_floor=""
case "$cur_prof" in
  performance)
    exp_boost="3"
    exp_floor="1024"
    ;;
  balanced)
    exp_boost="1"
    exp_floor="$(smallest_core_capacity)"
    ;;
  power-saver)
    exp_boost="1"
    exp_floor="0"
    ;;
esac

g16_boost="$(tr -d '[:space:]' < /sys/module/aurora/parameters/g16_submit_boost 2>/dev/null || echo MISSING)"
if [[ -n "$exp_boost" ]]; then
  if [[ "$g16_boost" == "$exp_boost" ]]; then
    ok "GPU submit boost matches profile ($cur_prof -> aurora.g16_submit_boost = $g16_boost)"
  else
    fail "GPU submit boost mismatch (profile=$cur_prof, aurora.g16_submit_boost=$g16_boost, expected $exp_boost)"
  fi
else
  warn "Unknown power profile (${cur_prof:-empty}); aurora.g16_submit_boost=$g16_boost"
fi

if [[ -n "${REAL_USER:-}" && -n "$exp_floor" ]] && command -v uclampset >/dev/null 2>&1; then
  hypr_pid="$(pgrep -u "$REAL_USER" -x Hyprland 2>/dev/null | head -n1 || true)"
  if [[ -n "$hypr_pid" ]]; then
    hypr_uclamp="$(get_uclamp_min "$hypr_pid")"
    if [[ "$hypr_uclamp" == "$exp_floor" ]]; then
      ok "Hyprland uclamp_min matches $cur_prof profile ($hypr_uclamp)"
    else
      fail "Hyprland uclamp_min mismatch (profile=$cur_prof, pid=$hypr_pid, got=${hypr_uclamp:-unknown}, expected=$exp_floor)"
    fi
  else
    warn "Hyprland not running for $REAL_USER; skipping live Hyprland uclamp_min check"
  fi

  for exempt_proc in pipewire pipewire-pulse; do
    epid="$(pgrep -u "$REAL_USER" -x "$exempt_proc" 2>/dev/null | head -n1 || true)"
    if [[ -n "$epid" ]]; then
      euclamp="$(get_uclamp_min "$epid")"
      if [[ "$euclamp" == "0" ]]; then
        ok "Exempt daemon $exempt_proc uclamp_min = 0"
      else
        fail "Exempt daemon $exempt_proc uclamp_min = ${euclamp:-unknown} (expected 0)"
      fi
    else
      warn "Daemon $exempt_proc not running for $REAL_USER; skipping uclamp_min check"
    fi
  done
fi

if command -v iw >/dev/null 2>&1; then
  wifi_dev="wlan0"
  if ! iw dev "$wifi_dev" info >/dev/null 2>&1; then
    wifi_dev="$(iw dev 2>/dev/null | awk '/Interface/{print $2; exit}' || true)"
  fi
  if [[ -n "$wifi_dev" ]]; then
    wifi_ps="$(iw dev "$wifi_dev" get power_save 2>/dev/null | tr -d '\r' | sed 's/^[[:space:]]*//;s/[[:space:]]*$//' || true)"
    if [[ "$wifi_ps" == "Power save: on" ]]; then
      ok "Wi-Fi power save active ($wifi_dev: $wifi_ps)"
    else
      fail "Wi-Fi power save not active ($wifi_dev: ${wifi_ps:-unknown}, expected 'Power save: on')"
    fi
  else
    warn "No wireless interface found; skipping live Wi-Fi power_save check"
  fi
else
  warn "iw tool not installed; skipping live Wi-Fi power_save check"
fi

stat_int="$(sysctl -n vm.stat_interval 2>/dev/null || echo MISSING)"
wd_thresh="$(sysctl -n kernel.watchdog_thresh 2>/dev/null || echo MISSING)"
if [[ "$stat_int" == "10" && "$wd_thresh" == "30" ]]; then
  ok "Idle sysctls active (vm.stat_interval=$stat_int, kernel.watchdog_thresh=$wd_thresh)"
else
  fail "Idle sysctls mismatch (vm.stat_interval=$stat_int, kernel.watchdog_thresh=$wd_thresh; expected 10/30)"
fi

for cfg in \
  /etc/mkinitcpio.conf.d/95-j604-dwc3.conf \
  /usr/lib/modprobe.d/90-j604-shutdown-display-off.conf \
  /usr/lib/NetworkManager/conf.d/25-j604-brcmfmac-powersave.conf \
  /usr/lib/udev/rules.d/94-j604-camera-mains.rules \
  /usr/lib/systemd/user/omarchy-browser-prewarm.service.d/10-j604-wait-tray.conf \
  /usr/lib/systemd/user/omarchy-browser-prewarm.service.d/20-j604-chrome-nosme.conf \
  /usr/share/libalpm/hooks/92-j604-chrome-nosme.hook \
  /usr/lib/systemd/user/omarchy-j604-screensaver-inhibit.service \
  /usr/share/omarchy-j604/hypr/bounded-gestures.lua \
  /usr/share/omarchy-j604/hypr/macos-trackpad.lua \
  /usr/share/omarchy-j604/hypr/keybindings-platform-mods.lua \
  /etc/profile.d/zz-j604-bin.sh; do
  if [[ -f "$cfg" ]]; then
    ok "Config present: $cfg"
  else
    fail "Missing config: $cfg"
  fi
done

if [[ -x /usr/libexec/omarchy-j604-wait-tray ]]; then
  ok "Browser prewarm tray readiness helper present: /usr/libexec/omarchy-j604-wait-tray"
else
  fail "Missing executable /usr/libexec/omarchy-j604-wait-tray"
fi

if [[ -x /usr/libexec/omarchy-j604-screensaver-inhibit && -x /usr/libexec/omarchy-j604-wl-inhibit ]]; then
  ok "Session-persistent screensaver inhibit daemon & Wayland helper present"
else
  fail "Missing executable /usr/libexec/omarchy-j604-screensaver-inhibit or /usr/libexec/omarchy-j604-wl-inhibit"
fi

if [[ -f /usr/share/omarchy-platform/key-names ]] && grep -Eq '^[[:space:]]*ALT[[:space:]]+OPT[[:space:]]*$' /usr/share/omarchy-platform/key-names; then
  ok "Platform key-names maps ALT -> OPT (/usr/share/omarchy-platform/key-names)"
else
  fail "Missing 'ALT OPT' mapping in /usr/share/omarchy-platform/key-names"
fi

if [[ -x /usr/lib/omarchy-j604/bin/omarchy-menu-keybindings ]]; then
  ok "Keybindings platform modifier wrapper present: /usr/lib/omarchy-j604/bin/omarchy-menu-keybindings"
else
  fail "Missing executable /usr/lib/omarchy-j604/bin/omarchy-menu-keybindings"
fi

if [[ -r /usr/lib/omarchy-j604/libchrome-nosme.so && \
      -x /usr/lib/omarchy-j604/bin/google-chrome-stable && \
      -x /usr/lib/omarchy-j604/bin/omarchy-cmd-browser-handoff && \
      -x /usr/libexec/omarchy-j604-launch-browser-prewarm && \
      -x /usr/libexec/omarchy-j604-chrome-desktop-sync ]]; then
  ok "Chrome-only Widevine SME mask shim & wrappers present (/usr/lib/omarchy-j604/libchrome-nosme.so)"
else
  fail "Missing Chrome Widevine nosme shim or launcher wrapper files"
fi

if [[ -x /usr/bin/google-chrome-stable && -r /usr/share/applications/google-chrome.desktop ]]; then
  if [[ -r /usr/local/share/applications/google-chrome.desktop ]] && \
     grep -Eq '^Exec=/usr/lib/omarchy-j604/bin/google-chrome-stable([[:space:]]|$)' /usr/local/share/applications/google-chrome.desktop; then
    ok "Chrome desktop override active (/usr/local/share/applications/google-chrome.desktop -> J604 nosme wrapper)"
  else
    fail "Chrome desktop override missing or not pointing at /usr/lib/omarchy-j604/bin/google-chrome-stable"
  fi
fi

input_lua="${REAL_HOME}/.config/hypr/input.lua"
if [[ -f "$input_lua" ]] && awk '
  {
    line = $0
    sub(/--.*/, "", line)
    if (index(line, "/usr/share/omarchy-j604/hypr/bounded-gestures.lua") > 0) { found = 1; exit 0 }
  }
  END { exit (found ? 0 : 1) }
' "$input_lua"; then
  ok "Bounded touchpad gestures hook present: $input_lua"
else
  fail "Missing bounded touchpad gestures hook in $input_lua (expected pcall(dofile, \"/usr/share/omarchy-j604/hypr/bounded-gestures.lua\"))"
fi

hdr "6. Bootloader, Plymouth, Storage, LUKS, Touch ID & Display"
if grep -qs 'root\.key' /etc/mkinitcpio.conf /etc/mkinitcpio.conf.d/*.conf 2>/dev/null; then
  fail "Found unexpected root.key in mkinitcpio config!"
else
  ok "No LUKS auto-unlock keyfile in mkinitcpio"
fi

ply_theme=""
if command -v plymouth-set-default-theme >/dev/null 2>&1; then
  ply_theme="$(plymouth-set-default-theme 2>/dev/null | tr -d '[:space:]' || true)"
fi
if [[ -z "$ply_theme" && -r /etc/plymouth/plymouthd.conf ]]; then
  ply_theme="$(awk -F= '/^[[:space:]]*Theme[[:space:]]*=/{gsub(/[[:space:]]/,"",$2); print $2; exit}' /etc/plymouth/plymouthd.conf 2>/dev/null || true)"
fi
if [[ "$ply_theme" == "omarchy" ]]; then
  ok "Plymouth theme configured: $ply_theme"
else
  fail "Plymouth theme is '${ply_theme:-missing}' (expected omarchy)"
fi

if [[ -b /dev/mapper/root ]]; then
  luks_disc="$(lsblk -dno DISC-MAX /dev/mapper/root 2>/dev/null | tr -d '[:space:]' || true)"
  if [[ -n "$luks_disc" && "$luks_disc" != "0B" && "$luks_disc" != "0" ]]; then
    ok "LUKS2 discard enabled on /dev/mapper/root (DISC-MAX=$luks_disc)"
  else
    fail "LUKS2 discard disabled on /dev/mapper/root (DISC-MAX=${luks_disc:-unknown}; run 'sudo cryptsetup --allow-discards --persistent refresh root')"
  fi
else
  warn "No /dev/mapper/root block device found; skipping LUKS2 discard check"
fi

if [[ -x /usr/lib/omarchy-mac/touchid-eligibility ]]; then
  tid_elig="$(/usr/lib/omarchy-mac/touchid-eligibility 2>/dev/null | tr -d '[:space:]' || true)"
  if [[ "$tid_elig" == "available" || "$tid_elig" == "ready" ]]; then
    ok "Touch ID eligibility: $tid_elig (/usr/lib/omarchy-mac/touchid-eligibility)"
  else
    fail "Touch ID eligibility unexpected: ${tid_elig:-empty} (expected available or ready)"
  fi
else
  fail "Missing executable /usr/lib/omarchy-mac/touchid-eligibility"
fi

if [[ -r /run/omarchy-mac/touchid ]]; then
  tid_run="$(tr -d '[:space:]' < /run/omarchy-mac/touchid 2>/dev/null || true)"
  if [[ "$tid_run" == "available" || "$tid_run" == "ready" ]]; then
    ok "Touch ID runtime status: $tid_run (/run/omarchy-mac/touchid)"
  else
    fail "Touch ID runtime status unexpected: ${tid_run:-empty} (expected available or ready)"
  fi
else
  fail "Missing Touch ID runtime status file: /run/omarchy-mac/touchid"
fi

esp_dir=""
esp_unreadable=""
for d in /boot/efi /boot; do
  if [[ -f "$d/limine.conf" ]]; then
    if [[ -r "$d/limine.conf" ]]; then
      esp_dir="$d"
      break
    elif [[ -z "$esp_unreadable" ]]; then
      esp_unreadable="$d/limine.conf"
    fi
  elif [[ -d "$d" && ( ! -r "$d" || ! -x "$d" ) ]]; then
    if [[ -z "$esp_unreadable" ]]; then
      esp_unreadable="$d"
    fi
  fi
done
if [[ -n "$esp_dir" ]]; then
  if grep -Eq '^[[:space:]]*timeout:[[:space:]]*1[[:space:]]*$' "$esp_dir/limine.conf" && grep -Eq '^[[:space:]]*quiet:[[:space:]]*yes[[:space:]]*$' "$esp_dir/limine.conf"; then
    ok "Limine quiet/fast boot configured ($esp_dir/limine.conf)"
  else
    warn "Limine config missing timeout: 1 or quiet: yes ($esp_dir/limine.conf)"
  fi
elif [[ -n "$esp_unreadable" && "$EUID" -ne 0 ]]; then
  printf '  [SKIP] Limine config check skipped (%s not readable as non-root; re-run with sudo to verify)\n' "$esp_unreadable"
else
  warn "Could not find limine.conf in /boot or /boot/efi"
fi

efi_mp="/boot/efi"
[[ -d "$efi_mp" ]] || efi_mp="${esp_dir:-}"
if [[ -n "$efi_mp" && -d "$efi_mp" ]]; then
  efi_pct="$(df -P "$efi_mp" 2>/dev/null | awk 'NR==2 {gsub(/%/,"",$5); print $5}' || true)"
  if [[ "$efi_pct" =~ ^[0-9]+$ ]]; then
    if (( efi_pct < 80 )); then
      ok "ESP usage healthy ($efi_mp: ${efi_pct}% < 80%)"
    else
      fail "ESP usage high ($efi_mp: ${efi_pct}% >= 80%)"
    fi
  else
    warn "Could not determine disk usage for $efi_mp"
  fi
else
  warn "ESP mountpoint /boot/efi not present; skipping ESP usage check"
fi

tt_found=0
for tt_node in /sys/bus/platform/drivers/apple-dcp/*/panel_adaptation; do
  [[ -r "$tt_node" ]] || continue
  tt_val="$(tr -d '\0' < "$tt_node" 2>/dev/null | head -c 256 || true)"
  if [[ -n "${tt_val//[[:space:]]/}" ]]; then
    tt_found=1
    tt_is_identity="$(printf '%s\n' "$tt_val" | awk '
      {
        for (i = 1; i <= NF; i++) {
          if ($i ~ /^-?[0-9]+(\.[0-9]+)?$/) vals[++n] = $i + 0
        }
      }
      END {
        if (n == 9) {
          # 3x3 identity matrix: [1,0,0, 0,1,0, 0,0,1]
          eps = 0.0005
          id = 1
          for (k = 1; k <= 9; k++) {
            expv = (k == 1 || k == 5 || k == 9) ? 1.0 : 0.0
            d = vals[k] - expv
            if (d < 0) d = -d
            if (d > eps) { id = 0; break }
          }
          print id
        } else if (n == 3) {
          eps = 0.0005
          id = 1
          for (k = 1; k <= 3; k++) {
            d = vals[k] - 1.0
            if (d < 0) d = -d
            if (d > eps) { id = 0; break }
          }
          print id
        } else {
          print -1
        }
      }
    ')"
    if [[ "$tt_is_identity" == "0" ]]; then
      ok "True Tone DCP panel_adaptation active & non-identity ($tt_node)"
    elif [[ -e /etc/omarchy-mac/truetone-off ]]; then
      warn "True Tone DCP panel_adaptation is identity (disabled by /etc/omarchy-mac/truetone-off)"
    else
      fail "True Tone DCP panel_adaptation is identity or unparsed ($tt_node: $tt_val)"
    fi
    break
  fi
done
if [[ "$tt_found" -eq 0 ]]; then
  fail "True Tone DCP panel_adaptation missing, unreadable, or empty (/sys/bus/platform/drivers/apple-dcp/*/panel_adaptation)"
fi

edid_found=0
for edid_path in /sys/class/drm/card*-eDP-1/edid; do
  [[ -e "$edid_path" ]] || continue
  edid_found=1
  edid_bytes="$(wc -c < "$edid_path" 2>/dev/null | tr -d '[:space:]' || echo 0)"
  if [[ "$edid_bytes" =~ ^[0-9]+$ && "$edid_bytes" -gt 0 ]]; then
    ok "eDP-1 EDID populated ($edid_path: $edid_bytes bytes)"
  else
    fail "eDP-1 EDID is empty ($edid_path: ${edid_bytes:-0} bytes; HDR/VRR capabilities will be lost)"
  fi
  break
done
if [[ "$edid_found" -eq 0 ]]; then
  fail "eDP-1 EDID sysfs node missing (/sys/class/drm/card*-eDP-1/edid)"
fi

if [[ -n "${REAL_USER:-}" && -n "${REAL_UID:-}" ]]; then
  hsig="$(ls -1 "/run/user/$REAL_UID/hypr" 2>/dev/null | head -n1 || true)"
  if [[ -n "$hsig" ]]; then
    mon_all="$(run_as_user env XDG_RUNTIME_DIR="/run/user/$REAL_UID" HYPRLAND_INSTANCE_SIGNATURE="$hsig" hyprctl monitors all 2>/dev/null || true)"
    edp_block="$(printf '%s\n' "$mon_all" | awk '/^Monitor eDP-1([[:space:]]|$)/{f=1; next} /^Monitor /{if (f) exit} f{print}')"

    mon_fmt="$(extract_mon_field "$edp_block" currentFormat)"
    if [[ "$mon_fmt" == *2101010* || "$mon_fmt" == *16161616* ]]; then
      ok "eDP-1 running in 10-bit+ wide-gamut mode ($mon_fmt)"
    else
      fail "eDP-1 not in 10-bit mode (currentFormat=${mon_fmt:-unknown}; required for always-on PQ XDR)"
    fi

    mon_hz="$(printf '%s\n' "$edp_block" | awk 'match($0, /[0-9]+x[0-9]+@[0-9]+(\.[0-9]+)?/) { s = substr($0, RSTART, RLENGTH); sub(/^.*@/, "", s); print s; exit }')"
    if [[ -n "$mon_hz" ]] && awk -v hz="$mon_hz" 'BEGIN { exit !(hz + 0 >= 119.0 && hz + 0 <= 121.0) }'; then
      ok "eDP-1 refresh rate: ${mon_hz} Hz (120 Hz ProMotion)"
    else
      fail "eDP-1 refresh rate: ${mon_hz:-unknown} Hz (expected ~120 Hz)"
    fi

    mon_cm="$(extract_mon_field "$edp_block" colorManagementPreset)"
    if [[ "$mon_cm" == "hdr" ]]; then
      ok "eDP-1 colorManagementPreset: hdr (always-on XDR active)"
    else
      fail "eDP-1 colorManagementPreset: ${mon_cm:-missing} (expected hdr; check ${REAL_HOME}/.config/hypr/monitors.lua)"
    fi

    sdr_min="$(extract_mon_field "$edp_block" sdrMinLuminance)"
    if [[ -n "$sdr_min" ]] && awk -v v="$sdr_min" 'BEGIN { exit !(v + 0 >= 0.0045 && v + 0 <= 0.0055) }'; then
      ok "eDP-1 sdrMinLuminance: $sdr_min (PQ_REFERENCE_LUMINANCE floor 0.005)"
    else
      fail "eDP-1 sdrMinLuminance: ${sdr_min:-missing} (expected 0.005 from Aquamarine/Hyprland PQ_REFERENCE_LUMINANCE)"
    fi

    sdr_max="$(extract_mon_field "$edp_block" sdrMaxLuminance)"
    if [[ -n "$sdr_max" ]] && awk -v v="$sdr_max" 'BEGIN { exit !(v + 0 >= 99.5 && v + 0 <= 100.5) }'; then
      ok "eDP-1 sdrMaxLuminance: $sdr_max (PQ_REFERENCE_LUMINANCE white 100 nits)"
    else
      fail "eDP-1 sdrMaxLuminance: ${sdr_max:-missing} (expected 100 from Aquamarine/Hyprland PQ_REFERENCE_LUMINANCE)"
    fi

    for cap_key in hdr bt2020 chroma vrrCapable; do
      cap_val="$(extract_mon_field "$edp_block" "$cap_key")"
      if [[ "$cap_val" == "yes" ]]; then
        ok "eDP-1 capability $cap_key: yes"
      else
        fail "eDP-1 capability $cap_key: ${cap_val:-missing} (expected yes; check EDID/DRM HDR & VRR state)"
      fi
    done

    vrr_opt="$(run_as_user env XDG_RUNTIME_DIR="/run/user/$REAL_UID" HYPRLAND_INSTANCE_SIGNATURE="$hsig" hyprctl getoption misc:vrr 2>/dev/null | awk '/^int:/{print $2; exit}' || true)"
    if [[ "$vrr_opt" == "2" ]]; then
      ok "Hyprland VRR active (misc:vrr = 2)"
    else
      fail "Hyprland misc:vrr = ${vrr_opt:-unknown} (expected 2; check ${REAL_HOME}/.config/hypr/monitors.lua)"
    fi

    auto_hdr="$(run_as_user env XDG_RUNTIME_DIR="/run/user/$REAL_UID" HYPRLAND_INSTANCE_SIGNATURE="$hsig" hyprctl getoption render:cm_auto_hdr 2>/dev/null | awk '/^int:/{print $2; exit}' || true)"
    if [[ "$auto_hdr" == "1" ]]; then
      ok "Hyprland fullscreen auto-HDR active (render:cm_auto_hdr = 1)"
    else
      fail "Hyprland render:cm_auto_hdr = ${auto_hdr:-unknown} (expected 1; check ${REAL_HOME}/.config/hypr/looknfeel.lua)"
    fi

    hypr_binds="$(run_as_user env XDG_RUNTIME_DIR="/run/user/$REAL_UID" HYPRLAND_INSTANCE_SIGNATURE="$hsig" hyprctl binds 2>/dev/null || true)"
    have_lid_sw=0
    have_smc_lid=0
    printf '%s\n' "$hypr_binds" | grep -Fq 'Lid Switch' && have_lid_sw=1
    printf '%s\n' "$hypr_binds" | grep -Fq 'Apple SMC power/lid events' && have_smc_lid=1
    if [[ "$have_lid_sw" -eq 1 && "$have_smc_lid" -eq 1 ]]; then
      ok "Keep-awake lid switch bindings active (both 'Lid Switch' and 'Apple SMC power/lid events' rebound)"
    else
      fail "Keep-awake lid switch bindings incomplete (Lid Switch=$have_lid_sw, Apple SMC power/lid events=$have_smc_lid)"
    fi
  else
    warn "No active Hyprland session; skipping live eDP-1 format/120Hz/XDR/VRR/auto-HDR and lid-switch bind checks"
  fi
fi

hdr "7. Summary"
printf '  PASS: %d  |  WARN: %d  |  FAIL: %d\n' "$PASS" "$WARN" "$FAIL"
if [[ "$FAIL" -gt 0 ]]; then
  exit 1
fi
exit 0
