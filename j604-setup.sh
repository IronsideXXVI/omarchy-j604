#!/usr/bin/env bash
# j604-setup.sh — One-command installer for the [j604] Arch/Omarchy hardware
# repository on Apple M4 MacBook Pro 14" (J604 / T8132).
#
# Install:
#   curl -fsSL https://raw.githubusercontent.com/IronsideXXVI/omarchy-j604/main/j604-setup.sh | sudo bash
#
# Uninstall:
#   curl -fsSL https://raw.githubusercontent.com/IronsideXXVI/omarchy-j604/main/j604-setup.sh | sudo bash -s -- --uninstall
#
# Options:
#   --force        Bypass apple,j604 / aarch64 hardware guards (for testing)
#   --skip-stage1  Skip generating /boot/efi/aura-enroll-j604 Stage 1 kit
#   --uninstall    Remove [j604] repo, pre-refresh hook, keyring, and enroll kit
#   -h, --help     Show this help and exit

set -euo pipefail

readonly REPO_NAME="j604"
readonly REPO_URL="https://github.com/IronsideXXVI/omarchy-j604/releases/download/j604-aarch64"
readonly KEY_FPR="7038E83F1B24AA711153F8DEE2AA6E088A9B78BC"
readonly BEGIN_MARKER="# BEGIN J604 REPO"
readonly END_MARKER="# END J604 REPO"
readonly HDR_BEGIN_MARKER="-- BEGIN J604 HDR"
readonly HDR_END_MARKER="-- END J604 HDR"
readonly XDR_BEGIN_MARKER="-- BEGIN J604 XDR"
readonly XDR_END_MARKER="-- END J604 XDR"
readonly GESTURES_BEGIN_MARKER="-- BEGIN J604 GESTURES"
readonly GESTURES_END_MARKER="-- END J604 GESTURES"
readonly MACOS_TRACKPAD_BEGIN_MARKER="-- BEGIN J604 MACOS TRACKPAD"
readonly MACOS_TRACKPAD_END_MARKER="-- END J604 MACOS TRACKPAD"
readonly KEEP_AWAKE_BEGIN_MARKER="-- BEGIN J604 KEEP-AWAKE-LID"
readonly KEEP_AWAKE_END_MARKER="-- END J604 KEEP-AWAKE-LID"
readonly KEYBINDINGS_MODS_BEGIN_MARKER="-- BEGIN J604 KEYBINDINGS-MODS"
readonly KEYBINDINGS_MODS_END_MARKER="-- END J604 KEYBINDINGS-MODS"
readonly KBD_UNBINDS_BEGIN_MARKER="-- BEGIN J604 KBD UNBINDS"
readonly KBD_UNBINDS_END_MARKER="-- END J604 KBD UNBINDS"
readonly CHROME_AVD_BEGIN_MARKER="# BEGIN J604 CHROME AVD"
readonly CHROME_AVD_END_MARKER="# END J604 CHROME AVD"
readonly BOUNDED_GESTURES_LUA="/usr/share/omarchy-j604/hypr/bounded-gestures.lua"
readonly MACOS_TRACKPAD_LUA="/usr/share/omarchy-j604/hypr/macos-trackpad.lua"
readonly KEEP_AWAKE_LID_LUA="/usr/share/omarchy-j604/hypr/keep-awake-lid.lua"
readonly KEYBINDINGS_MODS_LUA="/usr/share/omarchy-j604/hypr/keybindings-platform-mods.lua"

# Configurable paths (defaults are standard live-system locations)
PACMAN_CONF="${J604_PACMAN_CONF:-/etc/pacman.conf}"
PACMAN_D_DIR="${J604_PACMAN_D_DIR:-/etc/pacman.d}"
PACMAN_CONF_J604="${PACMAN_D_DIR}/j604.conf"
PACMAN_LOCK="${J604_PACMAN_LOCK:-/var/lib/pacman/db.lck}"
PACMAN_SYNC_DIR="${J604_PACMAN_SYNC_DIR:-/var/lib/pacman/sync}"
COMPAT_FILE="${J604_COMPAT_FILE:-/proc/device-tree/compatible}"
DT_ESP_NODE="${J604_DT_ESP_NODE:-/proc/device-tree/chosen/asahi,efi-system-partition}"
ESP_DIR="${J604_ESP_DIR:-}"
AURA_SHARE="${J604_AURA_SHARE:-/usr/share/aura}"
FW_LIB_DIR="${J604_FW_LIB_DIR:-/lib/firmware}"
MKINITCPIO_CONF="${J604_MKINITCPIO_CONF:-/etc/mkinitcpio.conf}"
MKINITCPIO_CONF_D="${J604_MKINITCPIO_CONF_D:-/etc/mkinitcpio.conf.d}"
LUKS_ROOT_DEV="${J604_LUKS_ROOT_DEV:-/dev/mapper/root}"

FORCE=0
UNINSTALL=0
SKIP_STAGE1=0
ESP_LABEL="EFI - OMARC"
ESP_PARTUUID=""
STAGE1_GENERATED=0

TMPDIR_WORK=""
cleanup() {
  if [[ -n "$TMPDIR_WORK" && -d "$TMPDIR_WORK" ]]; then
    rm -rf "$TMPDIR_WORK"
  fi
}
trap cleanup EXIT

log()  { printf '==> %s\n' "$*"; }
info() { printf '  -> %s\n' "$*"; }
warn() { printf 'WARNING: %s\n' "$*" >&2; }
die()  { printf 'ERROR: %s\n' "$*" >&2; exit 1; }

usage() {
  cat <<'EOF'
Usage: j604-setup.sh [OPTIONS]

Configure the [j604] pacman repository on an Omarchy MacBook Pro 14" (M4 / J604),
install carried hardware packages, verify vendor firmware / Limine / UKI, and
generate a fresh-ESP Stage 1 aura recovery enrollment kit.

Options:
  --force        Bypass apple,j604 and aarch64 hardware guards
  --skip-stage1  Skip generating <ESP>/aura-enroll-j604
  --uninstall    Remove [j604] pacman config, Omarchy hook, keyring, and enroll kit
  -h, --help     Print this help and exit

Examples:
  curl -fsSL https://raw.githubusercontent.com/IronsideXXVI/omarchy-j604/main/j604-setup.sh | sudo bash
  curl -fsSL https://raw.githubusercontent.com/IronsideXXVI/omarchy-j604/main/j604-setup.sh | sudo bash -s -- --uninstall
EOF
}

parse_args() {
  while [[ $# -gt 0 ]]; do
    case "$1" in
      --force)       FORCE=1 ;;
      --uninstall)   UNINSTALL=1 ;;
      --skip-stage1) SKIP_STAGE1=1 ;;
      -h|--help)     usage; exit 0 ;;
      --)            shift; break ;;
      *)             printf 'Unknown option: %s\n' "$1" >&2; usage >&2; exit 2 ;;
    esac
    shift
  done
  if [[ $# -gt 0 ]]; then
    printf 'Unexpected arguments: %s\n' "$*" >&2
    usage >&2
    exit 2
  fi
}

# Public signing key for [j604] (ed25519, public key material only).
# Fingerprint: 7038E83F1B24AA711153F8DEE2AA6E088A9B78BC
emit_j604_pubkey() {
  cat <<'EOF'
-----BEGIN PGP PUBLIC KEY BLOCK-----

mDMEau0zphYJKwYBBAHaRw8BAQdAa7qFmsDqxulVhpO17YpM28wFIqRFXrBUkjn0
/dzoDgS0OUo2MDQgTGFiIHBhY2thZ2UgcmVwb3NpdG9yeSA8ajYwNC1yZXBvQGxv
Y2FsaG9zdC5pbnZhbGlkPoivBBMWCgBXFiEEcDjoPxskqnERU/je4qpuCIqbeLwF
AmrtM6YbFIAAAAAABAAObWFudTIsMi41KzEuMTIsMCwzAhsDBQsJCAcCAiICBhUK
CQgLAgQWAgMBAh4HAheAAAoJEOKqbgiKm3i8AiIBAKVffmGuUkYASNf/nDAez+li
Tz+wbU/uLZQ1mqNGvW2HAP9yBRh2ELEVTpZmCUjFPY+p+maxQYm6tJ9k28ZHaysB
Dg==
=87QG
-----END PGP PUBLIC KEY BLOCK-----
EOF
}

require_root() {
  if [[ "${J604_SKIP_ROOT_CHECK:-0}" == "1" ]]; then
    return 0
  fi
  if (( EUID != 0 )); then
    die "This script must be run as root (for example: curl -fsSL https://raw.githubusercontent.com/IronsideXXVI/omarchy-j604/main/j604-setup.sh | sudo bash)."
  fi
}

check_pacman_lock() {
  if [[ -e "$PACMAN_LOCK" ]]; then
    die "Pacman lock file exists at $PACMAN_LOCK. Wait for any running package manager to finish, then re-run."
  fi
}

check_hardware() {
  local arch compat_ok=0
  arch="${J604_ARCH:-$(uname -m)}"
  if [[ "$arch" != "aarch64" ]]; then
    if (( FORCE )); then
      warn "Host architecture is '$arch' (expected aarch64); continuing due to --force."
    else
      die "Unsupported architecture '$arch' (expected aarch64). Pass --force to override."
    fi
  fi

  if [[ -r "$COMPAT_FILE" ]]; then
    if tr '\0' '\n' < "$COMPAT_FILE" | grep -Fxq 'apple,j604'; then
      compat_ok=1
    fi
  fi
  if (( ! compat_ok )); then
    if (( FORCE )); then
      warn "Device tree ($COMPAT_FILE) does not report apple,j604; continuing due to --force."
    else
      die "This machine is not an Apple M4 MacBook Pro 14\" (apple,j604 not found in $COMPAT_FILE). Pass --force to override."
    fi
  fi
  info "Hardware guard OK (arch=${arch}, compatible=apple,j604${FORCE:+, force=${FORCE}})"
}

detect_esp() {
  if [[ -n "$ESP_DIR" ]]; then
    [[ -d "$ESP_DIR" ]] || die "Configured ESP directory does not exist: $ESP_DIR"
    return 0
  fi
  if command -v omarchy-mac-esp >/dev/null 2>&1; then
    local detected
    if detected="$(omarchy-mac-esp 2>/dev/null)" && [[ -n "$detected" && -d "$detected" ]]; then
      ESP_DIR="$detected"
      return 0
    fi
  fi
  if [[ -d /boot/efi ]]; then
    ESP_DIR="/boot/efi"
  elif [[ -d /boot ]]; then
    ESP_DIR="/boot"
  else
    ESP_DIR=""
  fi
}

# Resolve target desktop user home directories for ~/.config/omarchy/hooks/.
# Prints "user:group:home" lines.
resolve_hook_targets() {
  if [[ -n "${J604_HOOK_HOME:-}" ]]; then
    local u="${J604_HOOK_USER:-$(id -un)}"
    local g="${J604_HOOK_GROUP:-$(id -gn)}"
    printf '%s:%s:%s\n' "$u" "$g" "$J604_HOOK_HOME"
    return 0
  fi

  local u="${SUDO_USER:-}"
  if [[ -n "$u" && "$u" != "root" ]]; then
    local ent home gid
    if ent="$(getent passwd "$u" 2>/dev/null)" && [[ -n "$ent" ]]; then
      gid="$(printf '%s' "$ent" | cut -d: -f4)"
      home="$(printf '%s' "$ent" | cut -d: -f6)"
    else
      gid="$u"
      home="/home/$u"
    fi
    if [[ -n "$home" && -d "$home" ]]; then
      printf '%s:%s:%s\n' "$u" "$gid" "$home"
      return 0
    fi
  fi

  # Fallback when invoked from a direct root shell without SUDO_USER:
  # target regular human users (UID 1000..65533) whose /home/* dir exists.
  if [[ -r /etc/passwd ]]; then
    awk -F: '$3 >= 1000 && $3 < 65534 && $6 ~ /^\/home\// { print $1 ":" $4 ":" $6 }' /etc/passwd |
      while IFS=: read -r pu pg ph; do
        [[ -d "$ph" ]] && printf '%s:%s:%s\n' "$pu" "$pg" "$ph"
      done
  fi
}

import_gpg_key() {
  log "Importing and locally signing [j604] GPG key (${KEY_FPR:0:8})"
  command -v pacman-key >/dev/null 2>&1 || die "pacman-key not found."

  local tmpkey="$TMPDIR_WORK/j604.asc"
  emit_j604_pubkey > "$tmpkey"

  if command -v gpg >/dev/null 2>&1; then
    local fprs count
    fprs="$(gpg --show-keys --with-colons "$tmpkey" 2>/dev/null | awk -F: '$1 == "fpr" { print $10 }')"
    count="$(printf '%s\n' "$fprs" | grep -c . || true)"
    if [[ "$count" -ne 1 || "$fprs" != "$KEY_FPR" ]]; then
      die "Embedded GPG key fingerprint mismatch (got '${fprs}', expected '${KEY_FPR}')."
    fi
  fi

  if ! pacman-key --list-keys >/dev/null 2>&1; then
    info "Initializing pacman keyring"
    pacman-key --init
  fi

  pacman-key --add "$tmpkey"
  pacman-key --lsign-key "$KEY_FPR"

  local finger_out compact
  finger_out="$(pacman-key --finger "$KEY_FPR" 2>&1)" || die "pacman-key --finger $KEY_FPR failed."
  compact="$(printf '%s' "$finger_out" | tr -d '[:space:]')"
  if [[ "$compact" != *"$KEY_FPR"* ]]; then
    die "pacman-key --finger output did not confirm fingerprint $KEY_FPR."
  fi
  info "Key $KEY_FPR imported, locally signed, and verified"
}

write_j604_repo_conf() {
  log "Writing $PACMAN_CONF_J604"
  mkdir -p "$PACMAN_D_DIR"
  local tmp="$TMPDIR_WORK/j604.conf"
  cat > "$tmp" <<EOF
# J604 (M4 MacBook Pro 14") hardware carries repository.
# Included before [omarchy]/[core]/[extra]/[alarm] so omarchy update keeps
# carried hardware packages pinned to [j604] while all other packages update
# freely from upstream.
[${REPO_NAME}]
SigLevel = Required DatabaseRequired
Server = ${REPO_URL}
EOF
  if [[ -f "$PACMAN_CONF_J604" ]] && cmp -s "$tmp" "$PACMAN_CONF_J604"; then
    info "$PACMAN_CONF_J604 already up to date"
  else
    install -m 0644 "$tmp" "$PACMAN_CONF_J604"
    info "Wrote $PACMAN_CONF_J604"
  fi
}

# Idempotently place Include = <j604.conf> directly before the first
# non-[options] repository section in pacman.conf.
wire_pacman_conf() {
  local conf="$1"
  local j604_inc="$2"
  local backup="${conf}.pre-j604"

  [[ -f "$conf" ]] || die "Pacman config not found: $conf"

  if [[ ! -e "$backup" ]]; then
    cp -a "$conf" "$backup"
    info "Saved pre-j604 backup at $backup"
  fi

  local rendered="$TMPDIR_WORK/pacman.conf.new"
  awk -v inc="$j604_inc" -v bmark="$BEGIN_MARKER" -v emark="$END_MARKER" '
    BEGIN { in_block = 0; skip_one_blank = 0; inserted = 0; prev_blank = 0 }
    $0 == bmark { in_block = 1; next }
    in_block {
      if ($0 == emark) { in_block = 0; skip_one_blank = 1 }
      next
    }
    {
      line = $0
      gsub(/^[[:space:]]+|[[:space:]]+$/, "", line)
      if (skip_one_blank && line == "") {
        skip_one_blank = 0
        next
      }
      skip_one_blank = 0
      # Drop any legacy standalone Include line pointing to j604.conf
      if (line ~ /^Include[[:space:]]*=[[:space:]]*/) {
        val = line
        sub(/^Include[[:space:]]*=[[:space:]]*/, "", val)
        if (val == inc) { skip_one_blank = 1; next }
      }
      # Insert immediately before the first non-[options] [repo] header
      if (!inserted && line ~ /^\[[^]]+\]$/ && tolower(line) != "[options]") {
        if (NR > 1 && !prev_blank) { print "" }
        print bmark
        print "Include = " inc
        print emark
        print ""
        inserted = 1
      }
      print $0
      prev_blank = (line == "")
    }
    END {
      if (!inserted) {
        if (NR > 0 && !prev_blank) { print "" }
        print bmark
        print "Include = " inc
        print emark
      }
    }
  ' "$conf" > "$rendered"

  # Verify the include sits before the first non-[options] section (if any).
  awk -v inc="$j604_inc" '
    {
      line = $0
      gsub(/^[[:space:]]+|[[:space:]]+$/, "", line)
      if (line ~ /^Include[[:space:]]*=[[:space:]]*/) {
        val = line
        sub(/^Include[[:space:]]*=[[:space:]]*/, "", val)
        if (val == inc) { inc_count++; if (!seen_repo) inc_before_repo = 1 }
      } else if (line ~ /^\[[^]]+\]$/ && tolower(line) != "[options]") {
        seen_repo = 1
      }
    }
    END {
      if (inc_count != 1 || !inc_before_repo) exit 1
    }
  ' "$rendered" || die "Failed to verify Include placement in $conf."

  if cmp -s "$rendered" "$conf"; then
    info "$conf already has Include = $j604_inc before the first repo section"
  else
    install -m 0644 "$rendered" "$conf"
    info "Updated $conf with [j604] prioritized above upstream repos"
  fi
}

unwire_pacman_conf() {
  local conf="$1"
  local j604_inc="$2"
  [[ -f "$conf" ]] || return 0

  local rendered="$TMPDIR_WORK/pacman.conf.clean"
  awk -v inc="$j604_inc" -v bmark="$BEGIN_MARKER" -v emark="$END_MARKER" '
    BEGIN { in_block = 0; skip_one_blank = 0 }
    $0 == bmark { in_block = 1; next }
    in_block {
      if ($0 == emark) { in_block = 0; skip_one_blank = 1 }
      next
    }
    {
      line = $0
      gsub(/^[[:space:]]+|[[:space:]]+$/, "", line)
      if (line ~ /^Include[[:space:]]*=[[:space:]]*/) {
        val = line
        sub(/^Include[[:space:]]*=[[:space:]]*/, "", val)
        if (val == inc) { skip_one_blank = 1; next }
      }
      if (skip_one_blank && line == "") {
        skip_one_blank = 0
        next
      }
      skip_one_blank = 0
      print $0
    }
  ' "$conf" > "$rendered"

  if ! cmp -s "$rendered" "$conf"; then
    install -m 0644 "$rendered" "$conf"
    info "Removed [j604] Include from $conf"
  else
    info "No [j604] Include present in $conf"
  fi
}

# Create parent directories owned by user:group (only chowning newly created dirs).
ensure_user_dir() {
  local dir="$1" owner="$2"
  local -a to_create=()
  local cur="$dir"
  while [[ ! -d "$cur" && "$cur" != "/" && "$cur" != "." ]]; do
    to_create[${#to_create[@]}]="$cur"
    cur="$(dirname "$cur")"
  done
  local i=$(( ${#to_create[@]} - 1 ))
  while (( i >= 0 )); do
    mkdir -p "${to_create[$i]}"
    if [[ "${J604_SKIP_CHOWN:-0}" != "1" ]]; then
      chown "$owner" "${to_create[$i]}"
    fi
    i=$(( i - 1 ))
  done
}

install_pre_refresh_hook() {
  log "Installing Omarchy pre-refresh-pacman hook"
  local targets
  targets="$(resolve_hook_targets)"
  if [[ -z "$targets" ]]; then
    warn "No non-root user home directory detected; skipping pre-refresh-pacman hook."
    return 0
  fi

  local hook_tmp="$TMPDIR_WORK/10-j604.sh"
  cat > "$hook_tmp" <<'EOF'
#!/usr/bin/env bash
# Re-insert [j604] at the top of /etc/pacman.conf after omarchy-refresh-pacman
# renders a fresh channel pacman.conf and before pacman -Syyuu executes.
set -euo pipefail

PACMAN_CONF="${J604_PACMAN_CONF:-/etc/pacman.conf}"
J604_CONF="${J604_PACMAN_CONF_J604:-/etc/pacman.d/j604.conf}"
BEGIN_MARKER="# BEGIN J604 REPO"
END_MARKER="# END J604 REPO"

[[ -f "$J604_CONF" && -f "$PACMAN_CONF" ]] || exit 0

tmp="$(mktemp)"
trap 'rm -f "$tmp"' EXIT

awk -v inc="$J604_CONF" -v bmark="$BEGIN_MARKER" -v emark="$END_MARKER" '
  BEGIN { in_block = 0; skip_one_blank = 0; inserted = 0; prev_blank = 0 }
  $0 == bmark { in_block = 1; next }
  in_block {
    if ($0 == emark) { in_block = 0; skip_one_blank = 1 }
    next
  }
  {
    line = $0
    gsub(/^[[:space:]]+|[[:space:]]+$/, "", line)
    if (skip_one_blank && line == "") {
      skip_one_blank = 0
      next
    }
    skip_one_blank = 0
    if (line ~ /^Include[[:space:]]*=[[:space:]]*/) {
      val = line
      sub(/^Include[[:space:]]*=[[:space:]]*/, "", val)
      if (val == inc) { skip_one_blank = 1; next }
    }
    if (!inserted && line ~ /^\[[^]]+\]$/ && tolower(line) != "[options]") {
      if (NR > 1 && !prev_blank) { print "" }
      print bmark
      print "Include = " inc
      print emark
      print ""
      inserted = 1
    }
    print $0
    prev_blank = (line == "")
  }
  END {
    if (!inserted) {
      if (NR > 0 && !prev_blank) { print "" }
      print bmark
      print "Include = " inc
      print emark
    }
  }
' "$PACMAN_CONF" > "$tmp"

if ! cmp -s "$tmp" "$PACMAN_CONF"; then
  if (( EUID == 0 )) || [[ "${J604_HOOK_NO_SUDO:-0}" == "1" ]]; then
    install -m 0644 "$tmp" "$PACMAN_CONF"
  else
    sudo install -m 0644 "$tmp" "$PACMAN_CONF"
  fi
fi
EOF

  local u g h hook_dir hook_path
  while IFS=: read -r u g h; do
    [[ -n "$h" ]] || continue
    hook_dir="${h}/.config/omarchy/hooks/pre-refresh-pacman.d"
    hook_path="${hook_dir}/10-j604.sh"
    ensure_user_dir "$hook_dir" "${u}:${g}"
    install -m 0755 "$hook_tmp" "$hook_path"
    if [[ "${J604_SKIP_CHOWN:-0}" != "1" ]]; then
      chown "${u}:${g}" "$hook_path"
    fi
    info "Installed $hook_path (owner ${u}:${g})"
  done <<< "$targets"
}

remove_pre_refresh_hooks() {
  local targets
  targets="$(resolve_hook_targets)"
  local u g h hook_path
  while IFS=: read -r u g h; do
    [[ -n "$h" ]] || continue
    hook_path="${h}/.config/omarchy/hooks/pre-refresh-pacman.d/10-j604.sh"
    if [[ -f "$hook_path" ]]; then
      rm -f "$hook_path"
      info "Removed $hook_path"
    fi
  done <<< "$targets"
}

# Idempotently replace a marker-delimited block in place, or append it if absent.
upsert_marked_block() {
  local target_file="$1" bmark="$2" emark="$3" block_file="$4" owner="$5"
  local tmp_out="$TMPDIR_WORK/marked.$(basename "$target_file").new"

  if [[ -f "$target_file" && -s "$target_file" ]]; then
    if grep -Fxq -e "$bmark" "$target_file"; then
      awk -v bmark="$bmark" -v emark="$emark" -v bfile="$block_file" '
        BEGIN { in_block = 0; replaced = 0 }
        $0 == bmark {
          in_block = 1
          if (!replaced) {
            while ((getline bline < bfile) > 0) print bline
            close(bfile)
            replaced = 1
          }
          next
        }
        in_block {
          if ($0 == emark) in_block = 0
          next
        }
        { print $0 }
      ' "$target_file" > "$tmp_out"
    else
      cat "$target_file" > "$tmp_out"
      if [[ "$(tail -c 1 "$tmp_out" | wc -l | tr -d '[:space:]')" -eq 0 ]]; then
        printf '\n' >> "$tmp_out"
      fi
      printf '\n' >> "$tmp_out"
      cat "$block_file" >> "$tmp_out"
    fi
  else
    cat "$block_file" > "$tmp_out"
  fi

  if [[ -f "$target_file" ]] && cmp -s "$tmp_out" "$target_file"; then
    return 1
  fi
  install -m 0644 "$tmp_out" "$target_file"
  if [[ "${J604_SKIP_CHOWN:-0}" != "1" ]]; then
    chown "$owner" "$target_file"
  fi
  return 0
}

remove_marked_block() {
  local target_file="$1" bmark="$2" emark="$3" owner="$4"
  [[ -f "$target_file" ]] && grep -Fxq -e "$bmark" "$target_file" || return 1
  local tmp_out="$TMPDIR_WORK/marked.$(basename "$target_file").clean"
  awk -v bmark="$bmark" -v emark="$emark" '
    BEGIN { in_block = 0; skip_one_blank = 0 }
    $0 == bmark { in_block = 1; next }
    in_block {
      if ($0 == emark) { in_block = 0; skip_one_blank = 1 }
      next
    }
    {
      if (skip_one_blank && $0 == "") { skip_one_blank = 0; next }
      skip_one_blank = 0
      print $0
    }
  ' "$target_file" > "$tmp_out"
  if ! cmp -s "$tmp_out" "$target_file"; then
    install -m 0644 "$tmp_out" "$target_file"
    if [[ "${J604_SKIP_CHOWN:-0}" != "1" ]]; then
      chown "$owner" "$target_file"
    fi
    return 0
  fi
  return 1
}

configure_hypr_j604() {
  log "Configuring Hyprland eDP-1 XDR/VRR, fullscreen HDR, bounded gestures, keep-awake lid, and dead XF86Kbd unbinds"
  local targets
  targets="$(resolve_hook_targets)"
  if [[ -z "$targets" ]]; then
    warn "No non-root user home directory detected; skipping Hyprland setup."
    return 0
  fi

  local u g h hypr_dir monitors_lua looknfeel input_lua bindings_lua block_file
  while IFS=: read -r u g h; do
    [[ -n "$h" ]] || continue
    hypr_dir="${h}/.config/hypr"
    monitors_lua="${hypr_dir}/monitors.lua"
    looknfeel="${hypr_dir}/looknfeel.lua"
    input_lua="${hypr_dir}/input.lua"
    bindings_lua="${hypr_dir}/bindings.lua"
    ensure_user_dir "$hypr_dir" "${u}:${g}"

    # 1. monitors.lua: scope XDR strictly to rule.output == "eDP-1" (never output == "") + misc.vrr = 2
    if [[ -f "$monitors_lua" ]] && ! grep -Fxq -e "$XDR_BEGIN_MARKER" "$monitors_lua" && awk '
      {
        line = $0
        sub(/--.*/, "", line)
        if (line ~ /eDP-1/ && line ~ /cm[[:space:]]*=/) { found = 1; exit 0 }
      }
      END { exit (found ? 0 : 1) }
    ' "$monitors_lua"; then
      info "$monitors_lua already has custom eDP-1 color management (untouched)"
    else
      block_file="$TMPDIR_WORK/block.monitors.lua"
      cat > "$block_file" <<EOF
${XDR_BEGIN_MARKER}
-- Always-on 10-bit XDR (PQ HDR with dynamic EDR headroom) scoped strictly to
-- the built-in eDP-1 panel so external displays keep their own color rules.
-- Aquamarine + Hyprland auto-default sdr_min_luminance=0.005 and sdr_max_luminance=100
-- from Apple DCP PQ_REFERENCE_LUMINANCE.
do
  local prev_monitor = hl.monitor
  hl.monitor = function(rule)
    if type(rule) == "table" and rule.output == "eDP-1" then
      if rule.bitdepth == nil then rule.bitdepth = 10 end
      if rule.cm == nil then rule.cm = "hdr" end
    end
    return prev_monitor(rule)
  end
end
hl.monitor({ output = "eDP-1", bitdepth = 10, cm = "hdr" })
hl.config({ misc = { vrr = 2 } })
${XDR_END_MARKER}
EOF
      if upsert_marked_block "$monitors_lua" "$XDR_BEGIN_MARKER" "$XDR_END_MARKER" "$block_file" "${u}:${g}"; then
        info "Configured eDP-1-scoped 10-bit XDR and misc:vrr = 2 in $monitors_lua (owner ${u}:${g})"
      else
        info "$monitors_lua already has current J604 XDR/VRR block (untouched)"
      fi
    fi

    # 2. looknfeel.lua: fullscreen auto-HDR
    if [[ -f "$looknfeel" ]] && awk '
      {
        line = $0
        sub(/--.*/, "", line)
        if (line ~ /cm_auto_hdr[[:space:]]*=/) { found = 1; exit 0 }
      }
      END { exit (found ? 0 : 1) }
    ' "$looknfeel"; then
      info "$looknfeel already configures cm_auto_hdr (untouched)"
    else
      block_file="$TMPDIR_WORK/block.looknfeel.lua"
      cat > "$block_file" <<EOF
${HDR_BEGIN_MARKER}
-- Enable automatic fullscreen HDR on the J604 always-XDR panel.
hl.config({
  render = {
    cm_auto_hdr = 1,
  },
})
${HDR_END_MARKER}
EOF
      if upsert_marked_block "$looknfeel" "$HDR_BEGIN_MARKER" "$HDR_END_MARKER" "$block_file" "${u}:${g}"; then
        info "Configured fullscreen HDR (cm_auto_hdr = 1) in $looknfeel (owner ${u}:${g})"
      fi
    fi

    # 3. input.lua: bounded touchpad gestures
    if [[ -f "$input_lua" ]] && awk -v path="$BOUNDED_GESTURES_LUA" '
      {
        line = $0
        sub(/--.*/, "", line)
        if (index(line, path) > 0) { found = 1; exit 0 }
      }
      END { exit (found ? 0 : 1) }
    ' "$input_lua"; then
      info "$input_lua already loads $BOUNDED_GESTURES_LUA (untouched)"
    else
      block_file="$TMPDIR_WORK/block.gestures.lua"
      cat > "$block_file" <<EOF
${GESTURES_BEGIN_MARKER}
-- Bounded per-monitor 3-finger and 4-finger touchpad gestures.
pcall(dofile, "${BOUNDED_GESTURES_LUA}")
${GESTURES_END_MARKER}
EOF
      if upsert_marked_block "$input_lua" "$GESTURES_BEGIN_MARKER" "$GESTURES_END_MARKER" "$block_file" "${u}:${g}"; then
        info "Configured bounded touchpad gestures in $input_lua (owner ${u}:${g})"
      fi
    fi

    # 3b. input.lua: macos-trackpad.lua (macOS 27 pointer + scroll accel curves)
    if [[ -f "$input_lua" ]] && ! grep -Fxq -e "$MACOS_TRACKPAD_BEGIN_MARKER" "$input_lua" && awk -v path="$MACOS_TRACKPAD_LUA" '
      {
        line = $0
        sub(/--.*/, "", line)
        if (index(line, path) > 0) { found = 1; exit 0 }
      }
      END { exit (found ? 0 : 1) }
    ' "$input_lua"; then
      info "$input_lua already loads $MACOS_TRACKPAD_LUA (untouched)"
    else
      block_file="$TMPDIR_WORK/block.macos-trackpad.lua"
      cat > "$block_file" <<EOF
${MACOS_TRACKPAD_BEGIN_MARKER}
-- macOS 27 default pointer and two-finger scroll acceleration curves for apple-mtp-multi-touch.
pcall(dofile, "${MACOS_TRACKPAD_LUA}")
${MACOS_TRACKPAD_END_MARKER}
EOF
      if upsert_marked_block "$input_lua" "$MACOS_TRACKPAD_BEGIN_MARKER" "$MACOS_TRACKPAD_END_MARKER" "$block_file" "${u}:${g}"; then
        info "Wired macos-trackpad.lua in $input_lua (owner ${u}:${g})"
      else
        info "$input_lua already has current J604 macOS trackpad block (untouched)"
      fi
    fi

    # 4. bindings.lua: keep-awake-lid.lua
    if [[ -f "$bindings_lua" ]] && ! grep -Fxq -e "$KEEP_AWAKE_BEGIN_MARKER" "$bindings_lua" && awk -v path="$KEEP_AWAKE_LID_LUA" '
      {
        line = $0
        sub(/--.*/, "", line)
        if (index(line, path) > 0) { found = 1; exit 0 }
      }
      END { exit (found ? 0 : 1) }
    ' "$bindings_lua"; then
      info "$bindings_lua already loads $KEEP_AWAKE_LID_LUA (untouched)"
    else
      block_file="$TMPDIR_WORK/block.keep-awake-lid.lua"
      cat > "$block_file" <<EOF
${KEEP_AWAKE_BEGIN_MARKER}
-- Rebind Lid Switch and Apple SMC power/lid events for stay-awake lid handling.
pcall(dofile, "${KEEP_AWAKE_LID_LUA}")
${KEEP_AWAKE_END_MARKER}
EOF
      if upsert_marked_block "$bindings_lua" "$KEEP_AWAKE_BEGIN_MARKER" "$KEEP_AWAKE_END_MARKER" "$block_file" "${u}:${g}"; then
        info "Wired keep-awake-lid.lua in $bindings_lua (owner ${u}:${g})"
      else
        info "$bindings_lua already has current J604 keep-awake-lid block (untouched)"
      fi
    fi

    # 4b. bindings.lua: keybindings-platform-mods.lua (Super+K ALT -> OPT on Macs)
    if [[ -f "$bindings_lua" ]] && ! grep -Fxq -e "$KEYBINDINGS_MODS_BEGIN_MARKER" "$bindings_lua" && awk -v path="$KEYBINDINGS_MODS_LUA" '
      {
        line = $0
        sub(/--.*/, "", line)
        if (index(line, path) > 0) { found = 1; exit 0 }
      }
      END { exit (found ? 0 : 1) }
    ' "$bindings_lua"; then
      info "$bindings_lua already loads $KEYBINDINGS_MODS_LUA (untouched)"
    else
      block_file="$TMPDIR_WORK/block.keybindings-mods.lua"
      cat > "$block_file" <<EOF
${KEYBINDINGS_MODS_BEGIN_MARKER}
-- Prepend J604 wrapper dir to Hyprland PATH so Super+K renders Mac OPT labels.
pcall(dofile, "${KEYBINDINGS_MODS_LUA}")
${KEYBINDINGS_MODS_END_MARKER}
EOF
      if upsert_marked_block "$bindings_lua" "$KEYBINDINGS_MODS_BEGIN_MARKER" "$KEYBINDINGS_MODS_END_MARKER" "$block_file" "${u}:${g}"; then
        info "Wired keybindings-platform-mods.lua in $bindings_lua (owner ${u}:${g})"
      else
        info "$bindings_lua already has current J604 keybindings-mods block (untouched)"
      fi
    fi

    # 5. bindings.lua: unbind dead XF86Kbd* keys that MacBooks lack
    if [[ -f "$bindings_lua" ]] && ! grep -Fxq -e "$KBD_UNBINDS_BEGIN_MARKER" "$bindings_lua" && awk '
      {
        line = $0
        sub(/--.*/, "", line)
        if (line ~ /XF86KbdBrightnessUp/) { found = 1; exit 0 }
      }
      END { exit (found ? 0 : 1) }
    ' "$bindings_lua"; then
      info "$bindings_lua already handles XF86Kbd* unbinds (untouched)"
    else
      block_file="$TMPDIR_WORK/block.kbd-unbinds.lua"
      cat > "$block_file" <<EOF
${KBD_UNBINDS_BEGIN_MARKER}
-- MacBooks lack dedicated XF86Kbd* keys (Ctrl+F1/F2 control keyboard backlight).
hl.unbind("XF86KbdBrightnessUp")
hl.unbind("XF86KbdBrightnessDown")
hl.unbind("XF86KbdLightOnOff")
${KBD_UNBINDS_END_MARKER}
EOF
      if upsert_marked_block "$bindings_lua" "$KBD_UNBINDS_BEGIN_MARKER" "$KBD_UNBINDS_END_MARKER" "$block_file" "${u}:${g}"; then
        info "Configured dead XF86Kbd* unbinds in $bindings_lua (owner ${u}:${g})"
      else
        info "$bindings_lua already has current J604 XF86Kbd* unbinds (untouched)"
      fi
    fi
  done <<< "$targets"
}

configure_chrome_j604() {
  log "Configuring Chrome safe 8-bit AVD flags (~/.config/chrome-flags.conf)"
  local targets
  targets="$(resolve_hook_targets)"
  if [[ -z "$targets" ]]; then
    warn "No non-root user home directory detected; skipping Chrome flags setup."
    return 0
  fi

  local u g h cfg_dir flags_file tmp_flags
  while IFS=: read -r u g h; do
    [[ -n "$h" ]] || continue
    cfg_dir="${h}/.config"
    flags_file="${cfg_dir}/chrome-flags.conf"
    ensure_user_dir "$cfg_dir" "${u}:${g}"
    tmp_flags="$TMPDIR_WORK/chrome-flags.conf.new"

    if [[ -f "$flags_file" && -s "$flags_file" ]]; then
      # Preserve existing user/Omarchy flags while ensuring safe 8-bit AVD:
      # - Keep AcceleratedVideoDecodeLinuxGL enabled
      # - Disable AcceleratedVideoDecodeLinuxZeroCopyGL (avoids green zero-copy frames)
      # - Remove blanket AcceleratedVideoDecoder disable so 8-bit hardware decode works
      awk -v bmark="$CHROME_AVD_BEGIN_MARKER" -v emark="$CHROME_AVD_END_MARKER" '
        function filter_list(val, drop_a, drop_b,    n, arr, i, out) {
          n = split(val, arr, ",")
          out = ""
          for (i = 1; i <= n; i++) {
            if (arr[i] == "" || arr[i] == drop_a || arr[i] == drop_b) continue
            out = (out == "" ? arr[i] : out "," arr[i])
          }
          return out
        }
        function has_item(val, item,    n, arr, i) {
          n = split(val, arr, ",")
          for (i = 1; i <= n; i++) if (arr[i] == item) return 1
          return 0
        }
        BEGIN { in_block = 0; seen_enable = 0; seen_disable = 0; non_block = 0 }
        $0 == bmark { in_block = 1; next }
        in_block {
          if ($0 == emark) in_block = 0
          next
        }
        /^--enable-features=/ {
          val = substr($0, 19)
          val = filter_list(val, "AcceleratedVideoDecodeLinuxZeroCopyGL", "")
          if (!has_item(val, "AcceleratedVideoDecodeLinuxGL")) {
            val = (val == "" ? "AcceleratedVideoDecodeLinuxGL" : val ",AcceleratedVideoDecodeLinuxGL")
          }
          print "--enable-features=" val
          seen_enable = 1
          non_block++
          next
        }
        /^--disable-features=/ {
          val = substr($0, 20)
          val = filter_list(val, "AcceleratedVideoDecoder", "")
          if (!has_item(val, "AcceleratedVideoDecodeLinuxZeroCopyGL")) {
            val = (val == "" ? "AcceleratedVideoDecodeLinuxZeroCopyGL" : val ",AcceleratedVideoDecodeLinuxZeroCopyGL")
          }
          print "--disable-features=" val
          seen_disable = 1
          non_block++
          next
        }
        {
          if ($0 != "") non_block++
          print $0
        }
        END {
          if (non_block == 0) {
            print bmark
            print "--ozone-platform=wayland"
            print "--ozone-platform-hint=wayland"
            print "--enable-features=AcceleratedVideoDecodeLinuxGL,AcceleratedVideoEncoder"
            print "--disable-features=AcceleratedVideoDecodeLinuxZeroCopyGL"
            print emark
          } else if (!seen_enable || !seen_disable) {
            print bmark
            if (!seen_enable)  print "--enable-features=AcceleratedVideoDecodeLinuxGL"
            if (!seen_disable) print "--disable-features=AcceleratedVideoDecodeLinuxZeroCopyGL"
            print emark
          }
        }
      ' "$flags_file" > "$tmp_flags"
    else
      cat > "$tmp_flags" <<EOF
${CHROME_AVD_BEGIN_MARKER}
--ozone-platform=wayland
--ozone-platform-hint=wayland
--enable-features=AcceleratedVideoDecodeLinuxGL,AcceleratedVideoEncoder
--disable-features=AcceleratedVideoDecodeLinuxZeroCopyGL
${CHROME_AVD_END_MARKER}
EOF
    fi

    if [[ -f "$flags_file" ]] && cmp -s "$tmp_flags" "$flags_file"; then
      info "$flags_file already has safe 8-bit AVD flags (untouched)"
    else
      install -m 0644 "$tmp_flags" "$flags_file"
      if [[ "${J604_SKIP_CHOWN:-0}" != "1" ]]; then
        chown "${u}:${g}" "$flags_file"
      fi
      info "Configured Chrome safe 8-bit AVD flags in $flags_file (owner ${u}:${g})"
    fi
  done <<< "$targets"
}

unconfigure_hypr_j604() {
  local targets
  targets="$(resolve_hook_targets)"
  local u g h monitors_lua looknfeel input_lua bindings_lua flags_file
  while IFS=: read -r u g h; do
    [[ -n "$h" ]] || continue
    monitors_lua="${h}/.config/hypr/monitors.lua"
    if remove_marked_block "$monitors_lua" "$XDR_BEGIN_MARKER" "$XDR_END_MARKER" "${u}:${g}"; then
      info "Removed J604 XDR block from $monitors_lua"
    fi

    looknfeel="${h}/.config/hypr/looknfeel.lua"
    if remove_marked_block "$looknfeel" "$HDR_BEGIN_MARKER" "$HDR_END_MARKER" "${u}:${g}"; then
      info "Removed J604 HDR block from $looknfeel"
    fi

    input_lua="${h}/.config/hypr/input.lua"
    if remove_marked_block "$input_lua" "$GESTURES_BEGIN_MARKER" "$GESTURES_END_MARKER" "${u}:${g}"; then
      info "Removed J604 gestures block from $input_lua"
    fi
    if remove_marked_block "$input_lua" "$MACOS_TRACKPAD_BEGIN_MARKER" "$MACOS_TRACKPAD_END_MARKER" "${u}:${g}"; then
      info "Removed J604 macOS trackpad block from $input_lua"
    fi

    bindings_lua="${h}/.config/hypr/bindings.lua"
    if remove_marked_block "$bindings_lua" "$KEEP_AWAKE_BEGIN_MARKER" "$KEEP_AWAKE_END_MARKER" "${u}:${g}"; then
      info "Removed J604 keep-awake-lid block from $bindings_lua"
    fi
    if remove_marked_block "$bindings_lua" "$KEYBINDINGS_MODS_BEGIN_MARKER" "$KEYBINDINGS_MODS_END_MARKER" "${u}:${g}"; then
      info "Removed J604 keybindings-mods block from $bindings_lua"
    fi
    if remove_marked_block "$bindings_lua" "$KBD_UNBINDS_BEGIN_MARKER" "$KBD_UNBINDS_END_MARKER" "${u}:${g}"; then
      info "Removed J604 XF86Kbd* unbinds block from $bindings_lua"
    fi

    flags_file="${h}/.config/chrome-flags.conf"
    if remove_marked_block "$flags_file" "$CHROME_AVD_BEGIN_MARKER" "$CHROME_AVD_END_MARKER" "${u}:${g}"; then
      info "Removed J604 Chrome AVD block from $flags_file"
    fi
  done <<< "$targets"
}

install_j604_packages() {
  log "Syncing [${REPO_NAME}] package database and installing carried packages"
  command -v pacman >/dev/null 2>&1 || die "pacman not found."

  pacman -Sy --noconfirm

  local -a pkgs=() targets=()
  local p
  while IFS= read -r p; do
    [[ -n "$p" ]] && pkgs+=("$p")
  done < <(pacman -Slq "$REPO_NAME")

  if (( ${#pkgs[@]} == 0 )); then
    die "Repository [${REPO_NAME}] returned zero packages from 'pacman -Slq ${REPO_NAME}'."
  fi

  for p in "${pkgs[@]}"; do
    targets+=("${REPO_NAME}/${p}")
  done

  info "Installing ${#targets[@]} packages from [${REPO_NAME}]: ${pkgs[*]}"
  # --ask=4 sets ALPM_QUESTION_CONFLICT_PKG so clean package renames such as
  # asahi-fwextract -> aurora-fwextract replace cleanly under --noconfirm,
  # while explicit repo/pkg targets accept version transitions cleanly.
  pacman -S --needed --noconfirm --ask=4 "${targets[@]}"

  if [[ -f /usr/share/pacman/keyrings/j604.gpg ]]; then
    pacman-key --populate j604
  fi
}

verify_vendor_firmware() {
  log "Verifying J604 vendor firmware (ispane-j604.afpp)"
  local live_vendor="$FW_LIB_DIR/vendor/apple/ispane-j604.afpp"
  local live_direct="$FW_LIB_DIR/apple/ispane-j604.afpp"
  local esp_manifest="${ESP_DIR}/vendorfw/manifest.txt"

  local have_live=0 have_manifest=0
  [[ -f "$live_vendor" || -f "$live_direct" ]] && have_live=1
  if [[ -n "$ESP_DIR" && -f "$esp_manifest" ]] && grep -Fxq 'apple/ispane-j604.afpp' "$esp_manifest"; then
    have_manifest=1
  fi

  if (( have_live && have_manifest )); then
    info "ispane-j604.afpp already present (live and staged on ESP)"
    return 0
  fi

  if command -v asahi-fwupdate >/dev/null 2>&1; then
    info "Running asahi-fwupdate (aurora-fwextract) to refresh vendor firmware"
    if ! asahi-fwupdate; then
      warn "asahi-fwupdate returned non-zero; check ESP free space and /boot/efi/asahi/all_firmware.tar.gz."
    fi
  elif command -v asahi-fwextract >/dev/null 2>&1 && [[ -n "$ESP_DIR" && -f "$ESP_DIR/asahi/all_firmware.tar.gz" ]]; then
    info "Running asahi-fwextract directly against $ESP_DIR/asahi"
    local fw_tmp="$TMPDIR_WORK/vendorfw-new"
    mkdir -p "$fw_tmp"
    if asahi-fwextract "$ESP_DIR/asahi" "$fw_tmp"; then
      rm -rf "$ESP_DIR/vendorfw.new"
      mv "$fw_tmp" "$ESP_DIR/vendorfw.new"
      rm -rf "$ESP_DIR/vendorfw"
      mv "$ESP_DIR/vendorfw.new" "$ESP_DIR/vendorfw"
    else
      warn "asahi-fwextract failed."
    fi
  else
    warn "Neither asahi-fwupdate nor $ESP_DIR/asahi/all_firmware.tar.gz found; skipping firmware extraction."
  fi

  if [[ -f "$live_vendor" || -f "$live_direct" ]]; then
    info "ispane-j604.afpp verified in $FW_LIB_DIR"
  elif [[ -n "$ESP_DIR" && -f "$esp_manifest" ]] && grep -Fxq 'apple/ispane-j604.afpp' "$esp_manifest"; then
    info "ispane-j604.afpp staged in $esp_manifest (will load at /lib/firmware/vendor/ on next boot)"
  else
    warn "apple/ispane-j604.afpp not found in live firmware or $esp_manifest (camera ANE tuning may require newer macOS stub all_firmware.tar.gz)."
  fi
}

verify_limine_conf() {
  local limine_conf="$1"
  if [[ ! -f "$limine_conf" ]]; then
    warn "Limine config not found at $limine_conf; skipping Limine timeout/quiet check."
    return 0
  fi

  local has_t1=0 has_qy=0
  grep -Eq '^[[:space:]]*timeout:[[:space:]]*1[[:space:]]*$' "$limine_conf" && has_t1=1
  grep -Eq '^[[:space:]]*quiet:[[:space:]]*yes[[:space:]]*$' "$limine_conf" && has_qy=1

  if (( has_t1 && has_qy )); then
    info "$limine_conf already has timeout: 1 and quiet: yes (untouched)"
    return 0
  fi

  local tmp="$TMPDIR_WORK/limine.conf.new"
  awk '
    BEGIN { saw_timeout = 0; saw_quiet = 0; in_entries = 0; n = 0 }
    {
      line = $0
      if (line ~ /^[[:space:]]*\//) { in_entries = 1 }
      if (!in_entries && line ~ /^[[:space:]]*timeout:[[:space:]]*/) {
        if (!saw_timeout) {
          lines[++n] = "timeout: 1"
          saw_timeout = 1
        }
        next
      }
      if (!in_entries && line ~ /^[[:space:]]*quiet:[[:space:]]*/) {
        if (!saw_quiet) {
          lines[++n] = "quiet: yes"
          saw_quiet = 1
        }
        next
      }
      lines[++n] = line
    }
    END {
      if (!saw_timeout) { print "timeout: 1" }
      if (!saw_quiet)   { print "quiet: yes" }
      for (i = 1; i <= n; i++) { print lines[i] }
    }
  ' "$limine_conf" > "$tmp"

  local mode="0600"
  if stat -c '%a' "$limine_conf" >/dev/null 2>&1; then
    mode="$(stat -c '%a' "$limine_conf")"
  elif stat -f '%Lp' "$limine_conf" >/dev/null 2>&1; then
    mode="$(stat -f '%Lp' "$limine_conf")"
  fi
  install -m "$mode" "$tmp" "$limine_conf"
  info "Updated $limine_conf to ensure timeout: 1 and quiet: yes"
}

enable_luks_discards() {
  log "Checking LUKS2 discard (TRIM) on ${LUKS_ROOT_DEV}"
  if [[ ! -e "$LUKS_ROOT_DEV" ]]; then
    warn "No mapping at ${LUKS_ROOT_DEV}; skipping LUKS2 discard setup."
    return 0
  fi
  if ! command -v cryptsetup >/dev/null 2>&1 || ! command -v lsblk >/dev/null 2>&1; then
    warn "cryptsetup or lsblk not available; skipping LUKS2 discard setup."
    return 0
  fi

  local dm_name status_out disc_max
  dm_name="$(basename "$LUKS_ROOT_DEV")"
  status_out="$(cryptsetup status "$dm_name" 2>/dev/null || true)"
  if ! printf '%s\n' "$status_out" | grep -Eq '^[[:space:]]*type:[[:space:]]*LUKS2[[:space:]]*$'; then
    warn "${LUKS_ROOT_DEV} is not an active LUKS2 mapping; skipping LUKS2 discard setup."
    return 0
  fi

  disc_max="$(lsblk -dno DISC-MAX "$LUKS_ROOT_DEV" 2>/dev/null | tr -d '[:space:]' || true)"
  if [[ -n "$disc_max" && "$disc_max" != "0B" && "$disc_max" != "0" ]]; then
    info "LUKS2 discards already enabled on ${LUKS_ROOT_DEV} (DISC-MAX=${disc_max})"
    return 0
  fi

  info "Enabling persistent discards on LUKS2 mapping '${dm_name}'"
  if cryptsetup --allow-discards --persistent refresh "$dm_name"; then
    info "Enabled persistent LUKS2 discards on ${LUKS_ROOT_DEV}"
  else
    warn "Failed to enable persistent LUKS2 discards on ${LUKS_ROOT_DEV} (non-fatal)"
  fi
}

rebuild_initramfs_uki() {
  log "Verifying Limine configuration and rebuilding linux-aurora UKI"
  if [[ -n "$ESP_DIR" ]]; then
    verify_limine_conf "$ESP_DIR/limine.conf"
  fi

  # Reassure that no lab auto-unlock keyfile is baked into mkinitcpio config.
  if grep -qs 'root\.key' "$MKINITCPIO_CONF" "$MKINITCPIO_CONF_D"/*.conf 2>/dev/null; then
    warn "Found a reference to root.key in mkinitcpio configuration; review $MKINITCPIO_CONF and $MKINITCPIO_CONF_D."
  fi

  if command -v limine-mkinitcpio >/dev/null 2>&1; then
    info "Running limine-mkinitcpio linux-aurora"
    limine-mkinitcpio linux-aurora
  elif command -v limine-update >/dev/null 2>&1; then
    info "limine-mkinitcpio not present; running limine-update"
    limine-update
  else
    warn "Neither limine-mkinitcpio nor limine-update found; UKI was not rebuilt automatically."
  fi
}

detect_esp_identity() {
  local esp_dev="" uuid="" label=""

  if [[ -n "${J604_ESP_PARTUUID:-}" ]]; then
    uuid="$J604_ESP_PARTUUID"
    label="${J604_ESP_LABEL:-EFI - OMARC}"
  else
    if command -v findmnt >/dev/null 2>&1; then
      esp_dev="$(findmnt -no SOURCE --target "$ESP_DIR" 2>/dev/null || true)"
    fi
    if [[ -n "$esp_dev" ]] && command -v blkid >/dev/null 2>&1; then
      uuid="$(blkid -s PARTUUID -o value "$esp_dev" 2>/dev/null || true)"
      label="$(blkid -s LABEL -o value "$esp_dev" 2>/dev/null || true)"
    fi
    if [[ -z "$uuid" ]] && command -v findmnt >/dev/null 2>&1; then
      uuid="$(findmnt -no PARTUUID --target "$ESP_DIR" 2>/dev/null || true)"
    fi
    if [[ -z "$uuid" && -r "$DT_ESP_NODE" ]]; then
      uuid="$(tr -d '\0[:space:]' < "$DT_ESP_NODE")"
    fi
  fi

  uuid="$(printf '%s' "$uuid" | tr '[:upper:]' '[:lower:]')"
  if [[ ! "$uuid" =~ ^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$ ]]; then
    die "Could not determine valid GPT PARTUUID for ESP ($ESP_DIR, got '${uuid}')."
  fi
  ESP_PARTUUID="$uuid"
  ESP_LABEL="${label:-EFI - OMARC}"
}

generate_stage1_enroll_kit() {
  if (( SKIP_STAGE1 )); then
    log "Skipping Stage 1 enrollment kit (--skip-stage1)"
    return 0
  fi

  log "Generating dynamic Stage 1 aura Recovery enrollment kit on ESP"
  [[ -n "$ESP_DIR" && -d "$ESP_DIR" ]] || die "ESP directory not available for Stage 1 enroll kit."

  local raw_bin="$AURA_SHARE/stage1/aura-raw.bin"
  local fill_py="$AURA_SHARE/tools/fill_stage1_config.py"
  local macho_py="$AURA_SHARE/tools/macho_boot_object.py"
  local enroll_sh="$AURA_SHARE/tools/enroll-stage1.sh"

  local req
  for req in "$raw_bin" "$fill_py" "$macho_py" "$enroll_sh"; do
    if [[ ! -f "$req" ]]; then
      warn "Missing $req; skipping Stage 1 enroll kit generation."
      return 0
    fi
  done
  command -v python3 >/dev/null 2>&1 || die "python3 is required to generate Stage 1 enroll kit."

  detect_esp_identity
  info "Detected ESP $ESP_DIR: PARTUUID=$ESP_PARTUUID, LABEL='$ESP_LABEL'"

  local aura_ver="aura"
  if command -v pacman >/dev/null 2>&1; then
    aura_ver="$(pacman -Q aura 2>/dev/null || printf 'aura')"
  fi

  local s1work="$TMPDIR_WORK/stage1"
  local stage_out="$s1work/aura-enroll-j604"
  mkdir -p "$stage_out"

  python3 "$fill_py" \
    --input "$raw_bin" \
    --output "$s1work/aura-raw-filled.bin" \
    --esp-partuuid "$ESP_PARTUUID" \
    --stage2-path m1n1/boot-ctxr.bin \
    --window-ms 0

  python3 "$macho_py" --execute-window \
    "$s1work/aura-raw-filled.bin" \
    "$s1work/aura-boot-filled-padded.macho"

  local meta_file="$s1work/meta.env"
  python3 - "$AURA_SHARE/tools" "$s1work/aura-raw-filled.bin" "$s1work/aura-boot-filled-padded.macho" "$stage_out" "$meta_file" <<'PY'
import hashlib
import pathlib
import sys

tools_dir, filled_raw_path, padded_macho_path, out_dir, meta_path = sys.argv[1:6]
sys.path.insert(0, tools_dir)
import macho_boot_object as mbo

raw_bytes = pathlib.Path(filled_raw_path).read_bytes()
wrapped = mbo.wrap(raw_bytes)
head, padding, tail, kcrz = mbo.expand_execute_window(wrapped)

if padding <= 0 or (padding % 4096) != 0:
    raise SystemExit(f"Unexpected padding size: {padding}")

zero_blocks = padding // 4096
expected_size = len(head) + padding + len(tail)

# Compute streaming MD5 & SHA-256 of head + zeros + tail
h_md5 = hashlib.md5()
h_sha = hashlib.sha256()
h_md5.update(head)
h_sha.update(head)
zchunk = b"\x00" * (1024 * 1024)
rem = padding
while rem > 0:
    n = min(rem, len(zchunk))
    h_md5.update(zchunk[:n])
    h_sha.update(zchunk[:n])
    rem -= n
h_md5.update(tail)
h_sha.update(tail)
rebuilt_md5 = h_md5.hexdigest()
rebuilt_sha16 = h_sha.hexdigest()[:16]

# Cross-verify byte-for-byte MD5 and size against macho_boot_object.py output
file_md5 = hashlib.md5()
file_size = 0
with open(padded_macho_path, "rb") as fh:
    while True:
        buf = fh.read(1024 * 1024)
        if not buf:
            break
        file_md5.update(buf)
        file_size += len(buf)

if file_size != expected_size or file_md5.hexdigest() != rebuilt_md5:
    raise SystemExit(
        f"Split verification mismatch: file=({file_size}, {file_md5.hexdigest()}) "
        f"vs split=({expected_size}, {rebuilt_md5})"
    )

out = pathlib.Path(out_dir)
(out / "aura-boot-padded.prefix").write_bytes(head)
(out / "aura-boot-padded.suffix").write_bytes(tail)

prefix_md5 = hashlib.md5(head).hexdigest()
suffix_md5 = hashlib.md5(tail).hexdigest()

pathlib.Path(meta_path).write_text(
    f"PREFIX_MD5={prefix_md5}\n"
    f"SUFFIX_MD5={suffix_md5}\n"
    f"PADDED_MD5={rebuilt_md5}\n"
    f"PADDED_SHA16={rebuilt_sha16}\n"
    f"ZERO_BLOCKS={zero_blocks}\n"
    f"PREFIX_BYTES={len(head)}\n"
    f"SUFFIX_BYTES={len(tail)}\n"
    f"PADDING_BYTES={padding}\n"
    f"PADDED_BYTES={expected_size}\n",
    encoding="utf-8",
)
PY

  # shellcheck disable=SC1090
  source "$meta_file"

  install -m 0755 "$enroll_sh" "$stage_out/enroll-stage1.sh"

  local esp_label_sq aura_ver_sq
  esp_label_sq="$(printf '%s' "$ESP_LABEL" | sed "s/'/'\\\\''/g")"
  aura_ver_sq="$(printf '%s' "$aura_ver" | sed "s/'/'\\\\''/g")"

  # Write macOS 1TR Recovery (/bin/bash 3.2.57) compatible go.sh.
  cat > "$stage_out/go.sh" <<EOF
#!/bin/bash
# J604 Stage 1 aura enrollment script (generated for ${aura_ver}).
# ESP PARTUUID: ${ESP_PARTUUID}
# From macOS Recovery (1TR) Terminal:
#   diskutil mount "${ESP_LABEL}"
#   cd "/Volumes/${ESP_LABEL}/aura-enroll-j604"
#   bash go.sh                 (then type yes, then the volume owner password)
#
# Rebuilds the filled, padded Stage 1 Mach-O:
#   aura-boot-padded.prefix (${PREFIX_BYTES} B) + ${ZERO_BLOCKS} x 4096 zero bytes + aura-boot-padded.suffix (${SUFFIX_BYTES} B)
# = ${PADDED_BYTES} B (MD5 ${PADDED_MD5}, sha256 ${PADDED_SHA16}...)
# on a volume with >= 200,000,000 bytes free that passes a 1 MiB write test,
# verifies MD5 before kmutil sees it, enrolls with --compress, and deletes the
# temporary file on every exit path.
VOLUME="\${AURA_VOLUME:-Omarchy}"
ESP_LABEL='${esp_label_sq}'
PREFIX_MD5=${PREFIX_MD5}
SUFFIX_MD5=${SUFFIX_MD5}
PADDED_MD5=${PADDED_MD5}
ZERO_BLOCKS=${ZERO_BLOCKS}
NEED=200000000
MB_ZERO_MD5=b6d81b360a5672d80c27430f39153e2c
NAME=aura-boot-filled.rebuilt.macho
AURA_VER='${aura_ver_sq}'
EOF

  cat >> "$stage_out/go.sh" <<'EOF'

case "$0" in */*) cd "${0%/*}" || exit 1 ;; esac
ESP_ROOT="${PWD%/*}"
LOG="$PWD/enroll.log"
OUT=""
TEST=""

say() { echo "$*" | tee -a "$LOG"; }
have() { command -v "$1" > /dev/null 2>&1; }
md5of() {
    if have md5; then md5 -q "$1" 2> /dev/null
    elif have md5sum; then md5sum "$1" 2> /dev/null | sed 's/ .*//'
    fi
}
delete() {
    [ -n "$1" ] && [ -e "$1" ] || return 0
    if have rm; then rm -f "$1"; else : > "$1"; fi
    if [ -s "$1" ]; then say "  WARNING: could not delete $1"
    elif [ -e "$1" ]; then say "  note: $1 is left as an empty file (no rm in this Recovery)"
    fi
}
cleanup() {
    delete "$TEST"; TEST=""
    if [ -n "$OUT" ] && [ -e "$OUT" ]; then delete "$OUT"; [ -e "$OUT" ] || say "  removed the rebuilt file $OUT"; fi
    OUT=""
}
trap cleanup EXIT
trap 'exit 130' INT TERM HUP
stop() { cleanup; say ""; say "STOPPED: $*"; say "Nothing was enrolled. The log is $LOG."; sync; exit 1; }

Z=""; i=0
while [ $i -lt 256 ]; do Z="$Z\\0\\0\\0\\0\\0\\0\\0\\0\\0\\0\\0\\0\\0\\0\\0\\0"; i=$((i + 1)); done
zeros() {
    if have dd; then dd if=/dev/zero bs=4096 count="$1" 2> /dev/null
    else n=0; while [ $n -lt "$1" ]; do printf "$Z"; n=$((n + 1)); done
    fi
}
copyin() { if have cat; then cat "$1"; else tee < "$1"; fi; }
dufree() { diskutil info "$1" 2> /dev/null | sed -n 's/^.*Free Space:.*(\([0-9][0-9]*\) Bytes).*$/\1/p' | sed -n 1p; }
freeb() {
    f=""
    if have df; then
        a=$(df -k "$1" 2> /dev/null | sed -n '2s/^[^ ]*  *[0-9][0-9]*  *[0-9][0-9]*  *\([0-9][0-9]*\) .*/\1/p')
        [ -n "$a" ] && f=$((a * 1024))
    fi
    [ -n "$f" ] || f=$(dufree "$1")
    if [ -z "$f" ]; then
        case "$1" in /Volumes/*) r="${1#/Volumes/}"; mp="/Volumes/${r%%/*}" ;; *) mp=/ ;; esac
        f=$(dufree "$mp")
    fi
    echo "$f"
}
try_place() {
    d="$1"
    [ -d "$d" ] || { say "  skip  $d: not a directory"; return 1; }
    f=$(freeb "$d")
    [ -n "$f" ] || { say "  skip  $d: free space unknown"; return 1; }
    [ "$f" -ge "$NEED" ] 2> /dev/null || { say "  skip  $d: $f bytes free"; return 1; }
    TEST="$d/.aura-enroll-write-test"
    zeros 256 > "$TEST" 2> /dev/null
    m=$(md5of "$TEST")
    delete "$TEST"; TEST=""
    [ "$m" = "$MB_ZERO_MD5" ] || { say "  skip  $d: $f bytes free, but the 1 MB write test failed"; return 1; }
    say "  ok    $d: $f bytes free, 1 MB write test passed"
    return 0
}

say ""
say "=== go.sh (${AURA_VER} Stage 1), $(date)"
say "== 1. Files"
for f in enroll-stage1.sh aura-boot-padded.prefix aura-boot-padded.suffix; do
    [ -f "$f" ] || stop "$f is not here. Run:  cd \"/Volumes/${ESP_LABEL}/aura-enroll-j604\"  and run this again."
done
m=$(md5of aura-boot-padded.prefix); [ "$m" = "$PREFIX_MD5" ] || stop "aura-boot-padded.prefix is damaged (MD5 '$m')."
m=$(md5of aura-boot-padded.suffix); [ "$m" = "$SUFFIX_MD5" ] || stop "aura-boot-padded.suffix is damaged (MD5 '$m')."
say "  ok    prefix and suffix"
if [ -f "${ESP_ROOT}/m1n1/boot-ctxr.bin" ]; then
    say "  ok    Stage 2 ${ESP_ROOT}/m1n1/boot-ctxr.bin is present"
else
    stop "m1n1/boot-ctxr.bin is not on the EFI partition (${ESP_ROOT}), so Stage 1 would find no Stage 2."
fi
[ -d "/Volumes/$VOLUME" ] || diskutil mount "$VOLUME" > /dev/null 2>&1
[ -d "/Volumes/$VOLUME" ] || stop "/Volumes/$VOLUME is not mounted. Type:  diskutil mount $VOLUME  and run this again."

say "== 2. A place to rebuild ($NEED bytes free)"
P=()
for v in /Volumes/*; do
    case "$v" in "/Volumes/$VOLUME"|"$ESP_ROOT"|"/Volumes/Macintosh HD") ;; "/Volumes/$VOLUME"*) P[${#P[@]}]="$v" ;; esac
done
P[${#P[@]}]="${TMPDIR:-/tmp}"
for v in /Volumes/*; do
    case "$v" in "/Volumes/$VOLUME"*|"$ESP_ROOT"|"/Volumes/Macintosh HD") ;; *) P[${#P[@]}]="$v" ;; esac
done
PLACE=""; i=0
while [ $i -lt ${#P[@]} ]; do
    if try_place "${P[$i]}"; then PLACE="${P[$i]}"; break; fi
    i=$((i + 1))
done
if [ -z "$PLACE" ]; then
    diskutil mount "Macintosh HD - Data" > /dev/null 2>&1
    for v in "/Volumes/Macintosh HD - Data" "/Volumes/Data"; do
        if try_place "$v"; then PLACE="$v"; break; fi
    done
fi
[ -n "$PLACE" ] || stop "no place with $NEED bytes free takes a write."
say "  using $PLACE"

say "== 3. Rebuild the filled, padded aura Stage 1"
OUT="${PLACE%/}/$NAME"
{ copyin aura-boot-padded.prefix; zeros $ZERO_BLOCKS; copyin aura-boot-padded.suffix; } > "$OUT" 2> /dev/null
m=$(md5of "$OUT")
[ "$m" = "$PADDED_MD5" ] || stop "the rebuilt file's MD5 is '$m', not $PADDED_MD5 (disk full or a read error)."
say "  ok    $OUT, MD5 $m"

say "== 4. Enroll (aura's enroll-stage1.sh, kmutil configure-boot --compress)"
bash enroll-stage1.sh --compress --no-rollback --log "$LOG" "$VOLUME" "$OUT" "$PADDED_MD5"
rc=$?
cleanup
if [ $rc -eq 0 ]; then say "go.sh DONE: enrolled. Restart and pick $VOLUME."; else say "go.sh: enroll-stage1.sh returned $rc."; fi
sync
exit $rc
EOF
  chmod 0755 "$stage_out/go.sh"

  local dest="$ESP_DIR/aura-enroll-j604"
  local avail_kib
  avail_kib="$(df -Pk "$ESP_DIR" 2>/dev/null | awk 'NR == 2 { print $4 }')"
  if [[ -n "$avail_kib" && "$avail_kib" =~ ^[0-9]+$ && "$avail_kib" -lt 4096 ]]; then
    warn "ESP $ESP_DIR has only ${avail_kib} KiB free (< 4 MiB); skipping Stage 1 enroll kit staging."
    return 0
  fi
  rm -rf "${dest}.new"
  mkdir -p "${dest}.new"
  cp -a "$stage_out"/. "${dest}.new"/
  rm -rf "$dest"
  mv "${dest}.new" "$dest"
  STAGE1_GENERATED=1
  info "Staged Stage 1 kit at $dest (prefix=${PREFIX_BYTES}B, zeros=${ZERO_BLOCKS}x4096B, suffix=${SUFFIX_BYTES}B, MD5=${PADDED_MD5})"
}

do_uninstall() {
  log "Uninstalling [j604] repository configuration"
  unwire_pacman_conf "$PACMAN_CONF" "$PACMAN_CONF_J604"

  if [[ -f "$PACMAN_CONF_J604" ]]; then
    rm -f "$PACMAN_CONF_J604"
    info "Removed $PACMAN_CONF_J604"
  fi

  remove_pre_refresh_hooks
  unconfigure_hypr_j604

  if [[ -n "$ESP_DIR" && -d "$ESP_DIR/aura-enroll-j604" ]]; then
    rm -rf "$ESP_DIR/aura-enroll-j604"
    info "Removed $ESP_DIR/aura-enroll-j604"
  fi

  rm -f \
    "$PACMAN_SYNC_DIR/${REPO_NAME}.db" \
    "$PACMAN_SYNC_DIR/${REPO_NAME}.db.sig" \
    "$PACMAN_SYNC_DIR/${REPO_NAME}.files" \
    "$PACMAN_SYNC_DIR/${REPO_NAME}.files.sig"

  if command -v pacman >/dev/null 2>&1; then
    if pacman -Qq j604-keyring >/dev/null 2>&1; then
      pacman -R --noconfirm j604-keyring
      info "Removed j604-keyring package"
    fi
  fi

  if command -v pacman-key >/dev/null 2>&1; then
    if pacman-key --finger "$KEY_FPR" >/dev/null 2>&1; then
      pacman-key --delete "$KEY_FPR"
      info "Removed GPG key $KEY_FPR from pacman keyring"
    fi
  fi

  cat <<'EOF'

[j604] repository has been removed.
To move all previously carried packages back to upstream Omarchy/Arch packages:
  sudo pacman -Rns omarchy-j604-config   # if installed
  sudo pacman -Syyuu
EOF
}

print_summary() {
  cat <<EOF

========================================================================
J604 hardware enablement setup complete.
  - Repository:  [${REPO_NAME}] enabled first in ${PACMAN_CONF} (${PACMAN_CONF_J604})
  - Signing key: ${KEY_FPR}
  - Update hook: ~/.config/omarchy/hooks/pre-refresh-pacman.d/10-j604.sh
  - Reboot now to boot the installed J604 kernel, firmware, and UKI.
EOF
  if (( STAGE1_GENERATED )); then
    cat <<EOF

Optional (recommended) Stage 1 aura upgrade in macOS Recovery (1TR):
  1. Shut down, hold the power button until "Loading startup options",
     select Options -> Utilities -> Terminal.
  2. Run these 3 commands (type 'yes' and your macOS password when prompted):
       diskutil mount "${ESP_LABEL}"
       cd "/Volumes/${ESP_LABEL}/aura-enroll-j604"
       bash go.sh
  3. Restart into Omarchy.
EOF
  fi
  printf '========================================================================\n'
}

main() {
  parse_args "$@"
  require_root
  check_pacman_lock
  TMPDIR_WORK="$(mktemp -d)"
  detect_esp

  if (( UNINSTALL )); then
    do_uninstall
    exit 0
  fi

  check_hardware
  import_gpg_key
  write_j604_repo_conf
  wire_pacman_conf "$PACMAN_CONF" "$PACMAN_CONF_J604"
  install_pre_refresh_hook
  install_j604_packages
  configure_hypr_j604
  configure_chrome_j604
  verify_vendor_firmware
  enable_luks_discards
  rebuild_initramfs_uki
  generate_stage1_enroll_kit
  print_summary
}

main "$@"
