#!/usr/bin/env bash
# Plays missions of the campaign with the rewritten functions and compares the course with that of the original program.
#   scripts/port/check.sh PROGRAM OUTPUT_DIR MODE [MISSION...]     MODE: native, check or original; MISSION: 01 to 24 (default: all)
# native: the new functions play. The log of every step must equal the recorded one of the original.
# check: every new function also runs beside the original from the same state; result and memory must be equal. Slower.
# Needs from your own copy: XMN_GAME_DIR, and XMN_CHAIN (default .local/campaign) with the saves "after-NN-Name" and logs "logs/NN-Name.log"
# of a campaign that the original program played. XMN_JOBS: how many at a time (3). XMN_PORT_ONLY, XMN_PORT_SAMPLES: see src/port/port.h.
# Totals of all missions: OUTPUT_DIR/functions.txt (address, name, calls, compared, different, outside, garbage). Exit status 0: nothing differs.
set -euo pipefail
(($# >= 3)) || { sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0"; exit 2; }
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
XMN=$(realpath "$1") out=$(realpath -m "$2") mode=$3 chain=${XMN_CHAIN:-$root/.local/campaign}; shift 3
export XMN XMN_PORT=$mode XMN_GAME_DIR=${XMN_GAME_DIR:-$root/.local/game/X-Men}
[[ ! -e $out ]] || { echo "$out exists already" >&2; exit 2; }
mkdir -p "$out"
slot=(); ! command -v cpu-slot > /dev/null || slot=(cpu-slot)
play() { # name start finish previous
    local want got; want=$(sha256sum < "$chain/logs/$1.log" | cut -c1-16)
    if [[ $2 == new-profile ]]; then unset XMN_SAVES; else export XMN_SAVES=$chain/$4; fi
    XMN_PORT_REPORT=$out/$1.functions "${slot[@]}" timeout "${XMN_TIMEOUT:-1500}" "$root/scripts/campaign/run.sh" "$out/$1" "$2" "$1" "$3" arrive > "$out/$1.txt" 2>&1 < /dev/null || true
    got=$(sha256sum < "$out/$1/state.log" | cut -c1-16)
    local text; text=$(grep -cE 'differs in call|raised a fault' "$out/$1/log.txt" || true)
    if [[ $got == "$want" && $text == 0 ]]; then echo "SAME $1"; else
        echo "DIFFERENT $1: $(cmp "$chain/logs/$1.log" "$out/$1/state.log" 2>&1 | grep -oE 'line [0-9]+|EOF.*' || echo 'log equal'), $text messages, $(tail -1 "$out/$1.txt" | cut -c1-120)"; fi
}
previous=
while read -r name start finish _; do
    if (($# == 0)) || [[ " $* " == *" ${name%%-*} "* ]]; then
        [[ -f $chain/logs/$name.log ]] && play "$name" "$start" "$finish" "$previous" &
        while (($(jobs -r | wc -l) >= ${XMN_JOBS:-3})); do wait -n || true; done
    fi
    previous=after-$name
done < <(grep -E '^[0-9][0-9]-' "$root/scripts/campaign/all.sh") | tee "$out/result.txt"
wait
cat "$out"/*.functions 2> /dev/null | awk '{split($5,c,"=");split($6,m,"=");split($7,d,"=");split($8,o,"=");split($10,g,"="); k=$2" "$3; C[k]+=c[2];M[k]+=m[2];D[k]+=d[2];O[k]+=o[2];G[k]+=g[2]}
    END{for(k in C) print k,"calls="C[k],"compared="M[k],"different="D[k],"outside="O[k],"garbage="G[k]}' | sort > "$out/functions.txt"
echo "$(wc -l < "$out/functions.txt") functions, compared $(grep -vc 'compared=0 ' "$out/functions.txt" || true), different $(grep -vc 'different=0 ' "$out/functions.txt" || true)"
grep -q . "$out/result.txt" && ! grep -q '^DIFFERENT' "$out/result.txt"
