#!/usr/bin/env bash
# Compares the functions of the menus that the game itself hardly uses: a program with its own menu script (tests/menus/lab) runs with the original
# functions and with the rewritten ones; then every function runs beside the original, again with only those that were not compared so far.
#   scripts/port/menu_lab.sh LAB_PROGRAM OUTPUT_DIR     LAB_PROGRAM: ninja xmn_menu_lab. Environment as for check.sh. Exit status 0: nothing differs.
set -euo pipefail
(($# == 2)) || { sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0"; exit 2; }
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd) program=$(realpath "$1") out=$(realpath -m "$2")
game=${XMN_GAME_DIR:-$root/.local/game/X-Men}
[[ ! -e $out ]] || { echo "$out exists already" >&2; exit 2; }
slot=(); ! command -v cpu-slot > /dev/null || slot=(cpu-slot)
play() { # name port only
    local to=$out/$1
    mkdir -p "$to/data"
    printf 'limit 600\nwait_state menu\nwait_steps 900\nquit\n' > "$to/script.txt"
    [[ -z ${3-} ]] || export XMN_PORT_ONLY=$3
    XDG_STATE_HOME=${XDG_STATE_HOME:-$to/state} XDG_CACHE_HOME=${XDG_CACHE_HOME:-$to/cache} LAB=$to/lab.txt XMN_PORT=$2 XMN_PORT_SAMPLES=1 XMN_PORT_REPORT=$to/functions.txt \
        SDL_AUDIO_DRIVER=dummy "${slot[@]}" timeout 900 "$program" --skip-launcher --headless --no-pictures --lockstep --no-movies --classic --render-size 640x480 \
        --game-dir "$game" --data-dir "$to/data" --config-dir "$to/config" --script "$to/script.txt" --output-dir "$to" > "$to/log.txt" 2>&1 < /dev/null \
        || { echo "FAILED $1: exit status $?"; return 1; }
    tail -1 "$to/lab.txt" | grep -q '^done' || { echo "FAILED $1: it did not get to its end"; return 1; }
}
play original original; play native native
status=0
if cmp -s "$out/original/lab.txt" "$out/native/lab.txt"; then echo "SAME: $(wc -l < "$out/original/lab.txt") lines of values"
else echo "DIFFERENT: $(diff "$out/original/lab.txt" "$out/native/lab.txt" | grep -c '^<') of $(wc -l < "$out/original/lab.txt") lines of values, see $out"; status=1; fi
left= round=0; : > "$out/compared"
while :; do
    round=$((round + 1)); (play "check-$round" check "$left")
    awk '$3 ~ /^menus::/ {print $3, $6, $7}' "$out/check-$round/functions.txt" | sort -u > "$out/round"
    if grep -v 'different=0$' "$out/round"; then status=1; fi
    before=$(wc -l < "$out/compared")
    { grep -v 'compared=0 ' "$out/round" || true; } | cut -d' ' -f1 | sort -u - "$out/compared" > "$out/next"; mv "$out/next" "$out/compared"
    (($(wc -l < "$out/compared") > before)) || break
    ((round > 1)) || cut -d' ' -f1 "$out/round" | sort -u > "$out/all"
    left=$(comm -23 "$out/all" "$out/compared" | paste -sd,)
done
echo "$(wc -l < "$out/all") functions of the menus, compared $(wc -l < "$out/compared")"
exit $status
