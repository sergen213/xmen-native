#!/usr/bin/env bash
# Compares the rewritten functions that only other rewritten functions call: switched on alone, the original code calls them again.
#   scripts/port/inner.sh PROGRAM FUNCTIONS_TXT OUTPUT_DIR MISSION...      FUNCTIONS_TXT: functions.txt of a check run by check.sh
# Repeats with what is left until nothing new gets compared, and prints the names that no run reached. Environment as for check.sh.
set -euo pipefail
(($# >= 4)) || { sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0"; exit 2; }
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd) program=$1 list=$2 out=$3; shift 3
left() { awk '/ compared=0 / {print $2}' "$1" | sort; }
names=$(left "$list") round=0 status=0
while [[ -n $names ]]; do
    round=$((round + 1))
    mkdir -p "$out"; echo "$names" > "$out/names-$round.txt"
    XMN_PORT_ONLY=@$(realpath "$out/names-$round.txt") "$here/check.sh" "$program" "$out/$round" check "$@" | tail -1 || status=1
    next=$(left "$out/$round/functions.txt")
    [[ $next != "$names" ]] || break
    names=$next
done
[[ -z $names ]] || printf 'never compared: %s\n' "$(paste -sd' ' <<< "$names")"
exit $status
