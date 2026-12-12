#!/bin/bash
# Idempotently ensure the [j604] repository stanza sits immediately above
# [omarchy] in /etc/pacman.conf so channel switches (omarchy-refresh-pacman)
# never drop J604 hardware carries or downgrade them to older upstream packages.
set -euo pipefail

CONF="${J604_PACMAN_CONF:-/etc/pacman.conf}"
SERVER="${J604_REPO_SERVER:-https://github.com/IronsideXXVI/omarchy-j604/releases/download/j604-aarch64}"

[[ -f $CONF ]] || exit 0

python3 - "$CONF" "$SERVER" <<'PYEOF'
import os, sys, tempfile

conf_path, server_url = sys.argv[1], sys.argv[2]
with open(conf_path, "r", encoding="utf-8") as f:
    lines = f.readlines()

stanza = [
    "# J604 (M4 MacBook Pro 14\") hardware carries — listed first so omarchy update\n",
    "# keeps carried hardware packages pinned to [j604] while all other packages\n",
    "# update freely from [omarchy]/[core]/[extra]/[alarm].\n",
    "[j604]\n",
    "SigLevel = Required DatabaseOptional\n",
    f"Server = {server_url}\n",
    "\n",
]

# Strip any existing [j604] section (and its immediate leading comment block if ours)
out = []
i = 0
n = len(lines)
while i < n:
    s = lines[i].strip()
    if s == "[j604]":
        while out and out[-1].startswith("# ") and ("J604" in out[-1] or "[j604]" in out[-1] or "update freely from [omarchy]" in out[-1] or "keeps carried hardware" in out[-1]):
            out.pop()
        i += 1
        while i < n and not (lines[i].strip().startswith("[") and lines[i].strip().endswith("]")):
            i += 1
        continue
    out.append(lines[i])
    i += 1

# Insert [j604] immediately before [omarchy] (or at EOF if no [omarchy] section)
inserted = False
final = []
for line in out:
    if not inserted and line.strip() == "[omarchy]":
        final.extend(stanza)
        inserted = True
    final.append(line)
if not inserted:
    if final and not final[-1].endswith("\n"):
        final[-1] += "\n"
    if final and final[-1].strip():
        final.append("\n")
    final.extend(stanza)

if final == lines:
    sys.exit(0)

dir_name = os.path.dirname(os.path.abspath(conf_path))
fd, tmp_path = tempfile.mkstemp(prefix=".pacman.conf.j604.", dir=dir_name)
try:
    with os.fdopen(fd, "w", encoding="utf-8") as f:
        f.writelines(final)
    os.chmod(tmp_path, os.stat(conf_path).st_mode & 0o7777)
    os.replace(tmp_path, conf_path)
except Exception:
    try:
        os.unlink(tmp_path)
    except OSError:
        pass
    raise
PYEOF
