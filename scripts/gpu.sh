#!/usr/bin/env bash
# Runs one GPU job at a time, on the whole machine and for at most 120 seconds (XMN_GPU_SECONDS), and stops all further jobs
# when a GPU fault appeared while it ran. Usage: cpu-slot scripts/gpu.sh command...
# Takes the lock that all projects share by itself: do not put another `flock /run/user/UID/gpu-turn` around it.
set -u
root=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$root/.local"
shared=${XDG_RUNTIME_DIR_REAL:-/run/user/$UID}
[ -d "$shared" ] || shared=$root/.local
exec 9>>"$shared/gpu-turn"
flock 9
if [ -e "$root/.local/gpu.stop" ]; then echo "GPU tests are stopped: $(cat "$root/.local/gpu.stop")" >&2; exit 90; fi
start=$(date '+%Y-%m-%d %H:%M:%S')
timeout -k 10 "${XMN_GPU_SECONDS:-120}" "$@" 9>&-
code=$?
faults=$(journalctl -b -k --since "$start" --no-pager 2>/dev/null | grep -ciE 'NVRM: Xid|gpu hang|graphics reset|amdgpu.*(timeout|reset)')
if [ "${faults:-0}" -gt 0 ]; then echo "GPU fault during: $*" | tee "$root/.local/gpu.stop" >&2; exit 91; fi
exit $code
