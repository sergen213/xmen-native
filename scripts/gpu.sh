#!/usr/bin/env bash
# Runs one GPU job at a time and reports GPU faults that appeared while it ran. Usage: scripts/gpu.sh command...
set -u
root=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$root/.local"
exec 9>"$root/.local/gpu.lock"
flock 9
if [ -e "$root/.local/gpu.stop" ]; then echo "GPU tests are stopped: $(cat "$root/.local/gpu.stop")" >&2; exit 90; fi
start=$(date '+%Y-%m-%d %H:%M:%S')
"$@" 9>&-
code=$?
faults=$(journalctl -b -k --since "$start" --no-pager 2>/dev/null | grep -ciE 'NVRM: Xid|gpu hang|graphics reset|amdgpu.*(timeout|reset)')
if [ "${faults:-0}" -gt 0 ]; then echo "GPU fault during: $*" | tee "$root/.local/gpu.stop" >&2; exit 91; fi
exit $code
