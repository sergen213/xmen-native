#!/usr/bin/env bash
# Plays courses through the menus with the original functions and with the rewritten ones: log of the steps, saved games and the settings in
# the registry must be equal.
#   scripts/port/frontend.sh PROGRAM OUTPUT_DIR MODE [COURSE...]     MODE: original (twice, to see that a course repeats) | native | check | pictures | exchange
# exchange: each side goes on with the saved game that the other one has written. pictures: native, and the picture after every key as well; only with a software driver. Environment as for check.sh. Courses: frontend/*.txt.
set -euo pipefail
(($# >= 3)) || { sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0"; exit 2; }
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd) root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
program=$(realpath "$1") out=$(realpath -m "$2") mode=$3; shift 3
chain=${XMN_CHAIN:-$root/.local/campaign} game=${XMN_GAME_DIR:-$root/.local/game/X-Men}
[[ $mode == original || $mode == native || $mode == check || $mode == pictures || $mode == exchange ]] || { echo "unknown mode $mode" >&2; exit 2; }
[[ ! -e $out ]] || { echo "$out exists already" >&2; exit 2; }
mkdir -p "$out"
slot=(); ! command -v cpu-slot > /dev/null || slot=(cpu-slot)
play() { # course saves folder port; saves damaged:NAME are cut off, those of locked:NAME cannot be changed or deleted
    local to=$out/$1/$3 pictures=(--no-pictures) trouble=
    mkdir -p "$to/data/saves" "$to/config"
    [[ $2 != *:* ]] || { trouble=${2%%:*}; set -- "$1" "${2#*:}" "$3" "$4"; }
    if [[ $2 == /* ]]; then cp -r "$2/." "$to/data/saves/"
    elif [[ $2 != - ]]; then cp -r "$chain/$2/data/saves/." "$to/data/saves/" 2> /dev/null || cp -r "$chain/$2/." "$to/data/saves/"; fi
    case $trouble in
        damaged) find "$to/data/saves" -type f -size +0 -exec truncate -s 700 {} + ;;
        locked) find "$to/data/saves" -mindepth 1 -type d -exec chmod a-w {} + ;;
    esac
    { echo "limit $([[ $mode == check ]] && echo 5400 || echo 900)" # seconds; a comparison on a busy machine takes long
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
    [[ $trouble != locked ]] || find "$to/data/saves" -type d -exec chmod u+w {} +
}
# The first 4 bytes of Data.Dat, and so of the copy Data.Dat.bak, are the console's signature. Its functions are empty on the PC: the original
# writes what the stack of its worker thread happens to hold (0x47f830) and reads it into a word that it never looks at (0x47f650). The new code
# writes 0. Exactly these 4 bytes are left out; names, sizes and all other bytes must be equal.
same_saves() { # two data folders
    local a=$1 b=$2 f
    diff -rq -x Data.Dat -x Data.Dat.bak "$a" "$b" || return 1
    diff <(cd "$a" && find . -name 'Data.Dat*' | sort) <(cd "$b" && find . -name 'Data.Dat*' | sort) || return 1
    while read -r f; do
        [[ $(stat -c %s "$a/$f") == $(stat -c %s "$b/$f") ]] && cmp -i 4 "$a/$f" "$b/$f" || { echo "$f differs"; return 1; }
    done < <(cd "$a" && find . -type f \( -name Data.Dat -o -name Data.Dat.bak \))
}
course() { # name saves
    local a=$out/$1/original b=$out/$1/$mode port=$mode what=() n=0
    [[ $mode == pictures ]] && port=native
    [[ $mode == original ]] && b=$out/$1/again
    play "$1" "$2" original original & play "$1" "$2" "${b##*/}" "$port" & wait
    [[ $(cat "$a/exit") == 0 && $(cat "$b/exit") == 0 ]] || what+=("exit $(cat "$a/exit") and $(cat "$b/exit")")
    [[ -s $a/state.log ]] || what+=("no steps")
    cmp -s "$a/state.log" "$b/state.log" || what+=("log $(cmp "$a/state.log" "$b/state.log" 2>&1 | grep -oE 'line [0-9]+|EOF.*' || true)")
    same_saves "$a/data" "$b/data" > "$b/saves.txt" || what+=("saved games")
    diff -rq "$a/config" "$b/config" > "$b/settings.txt" || what+=("registry")
    grep -qE 'differs in call|raised a fault' "$b/log.txt" && what+=("$(grep -cE 'differs in call|raised a fault' "$b/log.txt") messages")
    if [[ $mode == pictures ]]; then
        grep -qi llvmpipe "$b/log.txt" || what+=("no software driver")
        for p in "$a"/[0-9]*.png; do [[ -f $p ]] || continue; n=$((n + 1)); cmp -s "$p" "$b/${p##*/}" || what+=("${p##*/}"); done
        ((n)) || what+=("no pictures")
    fi
    if ((${#what[@]})); then echo "DIFFERENT $1: ${what[*]:0:8}"; else echo "SAME $1: $(wc -l < "$a/state.log") steps$( ((n)) && echo ", $n pictures")"; fi
}
exchange() { # name saves: all four pairs of writer and reader end alike
    local what=() writer reader first=$out/$1/original-original
    play "$1" "$2" original original & play "$1" "$2" native native & wait
    for writer in original native; do
        find "$out/$1/$writer/data/saves" -type f | grep -q . || what+=("$writer saved nothing")
        for reader in original native; do play "$1" "$out/$1/$writer/data/saves" "$writer-$reader" "$reader" & done; wait
    done
    for writer in original native; do
        for reader in original native; do
            local to=$out/$1/$writer-$reader
            [[ $(cat "$to/exit") == 0 && -s $to/state.log ]] || what+=("$writer to $reader: exit $(cat "$to/exit")")
            cmp -s "$first/state.log" "$to/state.log" || what+=("$writer to $reader: log")
            same_saves "$first/data" "$to/data" > /dev/null || what+=("$writer to $reader: saved games")
            diff -rq "$first/config" "$to/config" > /dev/null || what+=("$writer to $reader: registry")
        done
    done
    # Without a saved game the course must end differently, or nobody would have had to read it.
    play "$1" - without original
    ! { cmp -s "$out/$1/without/state.log" "$first/state.log" && same_saves "$out/$1/without/data" "$first/data" > /dev/null; } || what+=("it does not matter whether there is a saved game")
    if ((${#what[@]})); then echo "DIFFERENT $1: ${what[*]}"; else echo "SAME $1: $(wc -l < "$first/state.log") steps for all four pairs"; fi
}
while read -r name saves _; do
    [[ $name == \#* || -z $name ]] && continue
    (($# == 0)) || [[ " $* " == *" $name "* ]] || continue
    echo "$name" >> "$out/started.txt"
    if [[ $mode == exchange ]]; then exchange "$name" "$saves" & else course "$name" "$saves" & fi
    while (($(jobs -r | wc -l) >= ${XMN_JOBS:-2})); do wait -n || true; done
done < "$here/frontend/courses.list" | tee "$out/result.txt"
wait
# A course without a verdict is a failure, too.
[[ -s $out/started.txt ]] || { echo "no such course" >&2; exit 2; }
while read -r name; do grep -qE "^(SAME|DIFFERENT) $name:" "$out/result.txt" || echo "DIFFERENT $name: no verdict"; done < "$out/started.txt" | tee "$out/missing.txt"
[[ ! -s $out/missing.txt ]] && ! grep -q '^DIFFERENT' "$out/result.txt"
