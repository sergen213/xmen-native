#!/usr/bin/env bash
# Plays missions of the campaign with the autopilot, from the main menu of a fresh installation, without pictures and without a GPU.
#   scripts/campaign/run.sh OUTPUT_DIR PART...      parts are the files of this folder without .txt, e.g. new-profile 01-StatueB
#                                                   PART@N: only the first N percent of its orders
# XMN: the program (build/linux-release/src/app/xmen-native). XMN_GAME_DIR: the player's copy. XMN_OPTIONS: more options, e.g. --debug.
# XMN_SAVES: saved games to start from, as the OUTPUT_DIR of an earlier run or a copy of its data/saves; then the first part is
# "continue" instead of "new-profile". Equal parts must give an equal OUTPUT_DIR/state.log.
# Ends with PASS (0), FAIL, or PARTIAL (3): every order was done, but with "auto invincible", which proves no mission.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd) root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
(($# >= 2)) || { sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0"; exit 2; }
out=$1; shift
[[ ! -e $out/state.log ]] || { echo "$out already holds a run" >&2; exit 2; }
# With a save the menu takes another course. An aborted run may have left one.
[[ $1 != new-profile || -z ${XMN_SAVES-} ]] || { echo "new-profile, but XMN_SAVES is set" >&2; exit 2; }
[[ $1 != new-profile || ! -e $out/data/saves/Save/Data.Dat ]] || { echo "$out already holds a saved game" >&2; exit 2; }
mkdir -p "$out/data/saves"
if [[ -n ${XMN_SAVES-} ]]; then
    saves=$XMN_SAVES
    [[ ! -d $saves/data/saves ]] || saves=$saves/data/saves
    [[ -f $saves/Save/Data.Dat ]] || { echo "no saved games in $XMN_SAVES" >&2; exit 2; }
    cp -r "$saves/." "$out/data/saves/"
fi
{
    echo "limit 300"
    for part; do
        echo "log part $part"
        if [[ $part == *@* ]]; then
            orders=$(grep -vE '^ *(#|$)' "$here/${part%@*}.txt")
            head -n $(($(wc -l <<< "$orders") * ${part#*@} / 100)) <<< "$orders"
        else cat "$here/$part.txt"; fi
    done
    echo quit
} > "$out/script.txt"
# Logs and shader caches of a test must not land among the player's own.
export XDG_STATE_HOME=${XDG_STATE_HOME:-$(realpath "$out")/state} XDG_CACHE_HOME=${XDG_CACHE_HOME:-$(realpath "$out")/cache}
# shellcheck disable=SC2086 # XMN_OPTIONS holds several words
SDL_AUDIO_DRIVER=dummy "${XMN:-$root/build/linux-release/src/app/xmen-native}" --skip-launcher --headless --no-pictures --lockstep --no-movies \
    --render-size 640x480 --game-dir "${XMN_GAME_DIR:?the folder of your copy of the game}" --data-dir "$out/data" --config-dir "$out/config" \
    --script "$out/script.txt" --output-dir "$out" --state-log "$out/state.log" ${XMN_OPTIONS-} > "$out/log.txt" 2>&1 < /dev/null && code=0 || code=$?
grep -E 'script: |autopilot: .*(done|reached)|FAIL|PARTIAL|error|warn' "$out/log.txt" | cut -c1-240 || true
result=PASS
((code == 0)) || result=FAIL
if ((code == 0)) && grep -q 'PARTIAL:' "$out/log.txt"; then result=PARTIAL code=3; fi
echo "$result: exit status $code, $(wc -l < "$out/state.log") steps, state log $(sha256sum < "$out/state.log" | cut -c1-16)"
exit "$code"
