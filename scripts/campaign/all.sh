#!/usr/bin/env bash
# Plays the whole campaign, one process for each mission: from the save that the mission before left, over results, upgrades, saving,
# map and briefing, until the next mission can be played.
#   scripts/campaign/all.sh OUTPUT_DIR [LAST]       LAST: number of the last mission to play (28)
# Prints one line for each mission and stops at the first that is not PASS. The same command goes on there: finished missions are kept.
# XMN and XMN_GAME_DIR as for run.sh. Two OUTPUT_DIRs of one program must give the same lines.
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd) root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
(($# == 1 || $# == 2)) || { sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0"; exit 2; }
mkdir -p "$1"
out=$(cd "$1" && pwd) last=$((10#${2:-28}))
export XMN=${XMN:-$root/build/linux-release/src/app/xmen-native}
unset XMN_SAVES
hash() { sha256sum < "$1" | cut -c1-16; }

# Runs of different programs must not be mixed.
program=$(hash "$XMN")
[[ -e $out/program ]] || echo "$program" > "$out/program"
[[ $(< "$out/program") == "$program" ]] || { echo "$out was begun with another program" >&2; exit 2; }

# mission, how it is reached, how it is left, the level that must follow
missions='
01-StatueB  new-profile    next-mission             Statue.StatueA
02-StatueA  continue       next-mission             Alk.AlkNCA
03-AlkNCA   continue       next-mission             Alk.AlkNCE
04-AlkNCE   continue       next-mission-2-left      Alk.AlkWOB
05-AlkWOB   continue-left  next-mission             Alk.AlkWOC
06-AlkWOC   continue       next-mission             Alk.AlkWOF
07-AlkWOF   continue       next-mission             Alk.AlkWOD
08-AlkWOD   continue       next-mission             Alk.AlkNCC
09-AlkNCC   continue       next-mission-brawling    Alk.AlkNCD
10-AlkNCD   continue       next-mission-relocation-right Nuclear.NuclearA
11-NuclearA continue-right next-mission-2           Nuclear.NuclearB
12-NuclearB continue       next-mission-hail        Nuclear.NuclearD
13-NuclearD continue       next-mission-spread-left Samurai.SamuraiA
14-SamuraiA continue-left  next-mission             Samurai.SamuraiC
15-SamuraiC continue       next-mission             Bridge.BridgeA
16-BridgeA  continue       next-mission             Bridge.BridgeB
17-BridgeB  continue       next-mission             Samurai.SamuraiB
18-SamuraiB continue       next-mission             Samurai.SamuraiE
19-SamuraiE continue       next-mission             Samurai.SamuraiF
20-SamuraiF continue       next-mission             Chase.ChaseA
21-ChaseA   continue       next-mission-beam        Chase.ChaseAB
22-ChaseAB  continue       next-mission-healing     Chase.ChaseBB
23-ChaseBB  continue       next-mission-rest-left   MMold.MMoldWOA
24-MMoldWOA continue-left  next-mission             MMold.MMoldNCA
25-MMoldNCA continue       next-mission             MMold.MMoldIMA
26-MMoldIMA continue       next-mission             MMold.MMoldNCB
27-MMoldNCB continue       next-mission             MMold.MMoldWOB
28-MMoldWOB continue       credits                  -
'
saves=
while read -r mission start finish next; do
    [[ -n $mission ]] || continue
    ((10#${mission%%-*} <= last)) || break
    dir=$out/$mission
    if [[ ! -e $dir/result ]]; then
        end=arrive
        [[ $next != - ]] || end=
        for part in "$mission" "$start" "$finish"; do
            [[ -e $here/$part.txt ]] || { echo "$mission NOT TESTED: there is no $part.txt"; exit 1; }
        done
        rm -rf "$dir"
        # shellcheck disable=SC2086 # end may be empty
        XMN_SAVES=$saves "$here/run.sh" "$dir" "$start" "$mission" "$finish" $end > "$out/$mission.txt" < /dev/null || true
        why=
        grep -q '^PASS:' "$out/$mission.txt" || why=$(grep -E 'script line|PARTIAL:|FAIL:' "$out/$mission.txt" | head -1 | cut -c1-160 || true)
        [[ -n $why ]] || grep -q 'reached: won' "$out/$mission.txt" || why="it was not won"
        [[ -n $why || $next == - ]] || tail -1 "$dir/state.log" | grep -q " level $next " || why="$next did not follow"
        if [[ -n $why ]] || ! grep -q '^PASS:' "$out/$mission.txt"; then echo "$mission FAIL ${why:-see $out/$mission.txt}"; exit 1; fi
        echo "$mission PASS $(wc -l < "$dir/state.log") steps, log $(hash "$dir/state.log"), save $(hash "$dir/data/saves/Save/Data.Dat")" > "$dir/result"
    fi
    cat "$dir/result"
    saves=$dir
done <<< "$missions"
