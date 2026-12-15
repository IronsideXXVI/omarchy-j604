#!/usr/bin/env bash
# On-demand J604 upstream PR watcher & carry-drop detector.
# Replaces the legacy Mac Mini PRWATCH launchd job with a fast, zero-daemon CLI.
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MANIFEST="${REPO_ROOT}/CARRIES.toml"

python3 - "$MANIFEST" <<'PY'
import concurrent.futures
import json
import subprocess
import sys
import tomllib

with open(sys.argv[1], "rb") as f:
    manifest = tomllib.load(f)

pr_map = {}
for pkg in manifest.get("packages", []):
    if pkg.get("status", "carried") == "dropped":
        continue
    for pr in pkg.get("upstream_prs", []):
        pr_map.setdefault(pr, []).append(pkg["name"])

def check_pr(ref):
    repo, num = ref.split("#", 1)
    p = subprocess.run(
        ["gh", "pr", "view", num, "--repo", repo,
         "--json", "state,title,mergedAt,reviewDecision,mergeable,statusCheckRollup"],
        capture_output=True, text=True, check=False
    )
    if p.returncode != 0:
        return ref, None
    return ref, json.loads(p.stdout)

print("=== 1. CARRIES.toml linked PRs (carry-drop & CI/review status) ===")
merged, closed, needs_attn = [], [], []
with concurrent.futures.ThreadPoolExecutor(max_workers=8) as ex:
    for ref, d in sorted(ex.map(check_pr, pr_map), key=lambda x: x[0]):
        if not d:
            continue
        st = d.get("state")
        pkgs = ", ".join(pr_map[ref])
        title = d.get("title", "")
        if st == "MERGED":
            merged.append((ref, pkgs, d.get("mergedAt", "")[:10], title))
        elif st == "CLOSED":
            closed.append((ref, pkgs, title))
        else:
            checks = d.get("statusCheckRollup") or []
            fails = [c.get("name") or c.get("context") for c in checks
                     if c.get("conclusion") in ("FAILURE", "TIMED_OUT", "CANCELLED")
                     or c.get("state") in ("FAILURE", "ERROR")]
            flags = []
            if fails:
                flags.append(f"CI FAIL ({', '.join(str(x) for x in fails[:3])})")
            if d.get("reviewDecision") == "CHANGES_REQUESTED":
                flags.append("CHANGES_REQUESTED")
            if d.get("mergeable") == "CONFLICTING":
                flags.append("CONFLICTING")
            if flags:
                needs_attn.append((ref, pkgs, " | ".join(flags), title))

if merged:
    print("READY TO DROP (upstream MERGED):")
    for ref, pkgs, dt, title in merged:
        print(f"  [MERGED {dt}] {ref} ({pkgs}): {title}")
else:
    print("  No carried PRs merged yet.")

if closed:
    print("CLOSED (not merged):")
    for ref, pkgs, title in closed:
        print(f"  [CLOSED] {ref} ({pkgs}): {title}")

if needs_attn:
    print("\nNEEDS ATTENTION (CI fail / changes requested / conflicts):")
    for ref, pkgs, flags, title in needs_attn:
        print(f"  {ref} ({pkgs}) -> {flags}")
        print(f"    {title}")
else:
    print("  All carried open PRs are CI-clean and conflict-free.")
PY

echo ""
echo "=== 2. Summary of all open upstream PRs (aurora-silicon/* & omacom/*) ==="
gh search prs --author IronsideXXVI --state open --limit 100 \
  --json repository \
  --jq 'map(select(.repository.nameWithOwner | test("^(aurora-silicon|omacom)/"))) | group_by(.repository.nameWithOwner) | map("  \(.[0].repository.nameWithOwner): \(length) open") | sort[]'
