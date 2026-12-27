#!/usr/bin/env bash
# Plays courses through the menus with the original functions and with the rewritten ones: log of the steps, saved games and the settings in
# the registry must be equal.
#   scripts/port/frontend.sh PROGRAM OUTPUT_DIR MODE [COURSE...]     MODE: original (twice, to see that a course repeats) | native | check | pictures
# pictures: native, and the picture after every key as well; only with a software driver. Environment as for check.sh. Courses: frontend/*.txt.
set -euo pipefail
(($# >= 3)) || { sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0"; exit 2; }
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd) root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
program=$(realpath "$1") out=$(realpath -m "$2") mode=$3; shift 3
chain=${XMN_CHAIN:-$root/.local/campaign} game=${XMN_GAME_DIR:-$root/.local/game/X-Men}
[[ $mode == original || $mode == native || $mode == check || $mode == pictures ]] || { echo "unknown mode $mode" >&2; exit 2; }
[[ ! -e $out ]] || { echo "$out exists already" >&2; exit 2; }
mkdir -p "$out"
slot=(); ! command -v cpu-slot > /dev/null || slot=(cpu-slot)
play() { # course saves folder port
    local to=$out/$1/$3 pictures=(--no-pictures)
    mkdir -p "$to/data/saves" "$to/config"
    if [[ $2 != - ]]; then cp -r "$chain/$2/data/saves/." "$to/data/saves/" 2> /dev/null || cp -r "$chain/$2/." "$to/data/saves/"; fi
    { echo "limit 900"
      if [[ $mode == pictures ]]; then awk '{print} /^wait_steps/ {printf "shot %03d.png\n", ++n}' "$here/frontend/$1.txt"; else cat "$here/frontend/$1.txt"; fi
      echo quit; } > "$to/script.txt"
    if [[ $mode == pictures ]]; then # every picture is drawn: the pause menu reads its keys with them
        pictures=(--renderer opengl)
        export LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe __GLX_VENDOR_LIBRARY_NAME=mesa
        export __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json CUDA_VISIBLE_DEVICES=
    fi
    export XDG_STATE_HOME=${XDG_STATE_HOME:-$to/state} XDG_CACHE_HOME=${XDG_CACHE_HOME:-$to/cache}
    XMN_PORT=$4 XMN_PORT_REPORT=$to/functions.txt SDL_AUDIO_DRIVER=dummy "${slot[@]}" timeout "${XMN_TIMEOUT:-1500}" "$program" --skip-launcher --headless "${pictures[@]}" \
        --lockstep --no-movies --classic --render-size 640x480 --game-dir "$game" --data-dir "$to/data" --config-dir "$to/config" --script "$to/script.txt" \
        --output-dir "$to" --state-log "$to/state.log" > "$to/log.txt" 2>&1 < /dev/null && echo 0 > "$to/exit" || echo $? > "$to/exit"
}
course() { # name saves
    local a=$out/$1/original b=$out/$1/$mode port=$mode what=() n=0
    [[ $mode == pictures ]] && port=native
    [[ $mode == original ]] && b=$out/$1/again
    play "$1" "$2" original original & play "$1" "$2" "${b##*/}" "$port" & wait
    [[ $(cat "$a/exit") == 0 && $(cat "$b/exit") == 0 ]] || what+=("exit $(cat "$a/exit") and $(cat "$b/exit")")
    [[ -s $a/state.log ]] || what+=("no steps")
    cmp -s "$a/state.log" "$b/state.log" || what+=("log $(cmp "$a/state.log" "$b/state.log" 2>&1 | grep -oE 'line [0-9]+|EOF.*')")
    diff -rq "$a/data" "$b/data" > "$b/saves.txt" || what+=("saved games")
    diff -rq "$a/config" "$b/config" > "$b/settings.txt" || what+=("registry")
    grep -qE 'differs in call|raised a fault' "$b/log.txt" && what+=("$(grep -cE 'differs in call|raised a fault' "$b/log.txt") messages")
    if [[ $mode == pictures ]]; then
        grep -qi llvmpipe "$b/log.txt" || what+=("no software driver")
        for p in "$a"/[0-9]*.png; do [[ -f $p ]] || continue; n=$((n + 1)); cmp -s "$p" "$b/${p##*/}" || what+=("${p##*/}"); done
        ((n)) || what+=("no pictures")
    fi
    if ((${#what[@]})); then echo "DIFFERENT $1: ${what[*]:0:8}"; else echo "SAME $1: $(wc -l < "$a/state.log") steps$( ((n)) && echo ", $n pictures")"; fi
}
while read -r name saves _; do
    [[ $name == \#* || -z $name ]] && continue
    (($# == 0)) || [[ " $* " == *" $name "* ]] || continue
    course "$name" "$saves" &
    while (($(jobs -r | wc -l) >= ${XMN_JOBS:-2})); do wait -n || true; done
done < "$here/frontend/courses.list" | tee "$out/result.txt"
wait
grep -q . "$out/result.txt" && ! grep -q '^DIFFERENT' "$out/result.txt"
