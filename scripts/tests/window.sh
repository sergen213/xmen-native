#!/bin/bash
# The real window under a real compositor: resize, minimise and restore, overlay (F10), screenshot (F12), full screen (F11).
#
#   scripts/headless.sh --size WxH scripts/tests/window.sh BUILD_DIR GAME_DIR [program options...]
#
# The window is changed through KWin's scripting interface. $XMN_SHOT names a file for pictures of the desktop.
# Exit status: 0 all is right, 1 otherwise, 77 when a program is missing.
set -u
build=$1 game=$2
shift 2
here=$(dirname "$(realpath "$0")")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
program=$(find "$build" -name xmen-native -type f -perm -u+x | head -1)
feeder=$(find "$build" -name xmn-fake-input -type f | head -1)
# shellcheck disable=SC2015
[ -n "$program" ] && [ -n "$feeder" ] && command -v busctl >/dev/null || { echo "window: xmen-native, xmn-fake-input or busctl is missing" >&2; exit 77; }
printf 'limit 600\nwait_state menu\nwait_steps 200\nlog READY\n' >"$work/script"
# Logs and shader caches of a test must not land among the player's own.
export XDG_STATE_HOME=$work/state XDG_CACHE_HOME=${XDG_CACHE_HOME:-$work/cache}
"$program" --game-dir "$game" --config-dir "$work/c" --data-dir "$work/d" --log-level debug --windowed --window-size 960x540 --no-movies \
    --script "$work/script" --output-dir "$work" "$@" 2>"$work/log" &
pid=$!
fail() { echo "FAIL $*" >&2; tail -n "${XMN_LINES:-15}" "$work/log" >&2; kill -TERM $pid 2>/dev/null; wait $pid; exit 1; }
wait_for() { # seconds, command...
    local end=$((SECONDS + $1)); shift
    until "$@"; do kill -0 $pid 2>/dev/null && ((SECONDS < end)) || return 1; sleep 0.1; done
}
number=0
kwin() { # JavaScript with the game's window as w
    number=$((number + 1))
    echo "const w = workspace.windowList().find(x => x.caption.startsWith('X-Men')); $1" >"$work/$number.js"
    # shellcheck disable=SC2015
    busctl --user call org.kde.KWin /Scripting org.kde.kwin.Scripting loadScript ss "$work/$number.js" "xmn$number" >/dev/null &&
        busctl --user call org.kde.KWin /Scripting org.kde.kwin.Scripting start >/dev/null || fail "KWin does not take scripts"
}
shot() { [ -z "${XMN_SHOT:-}" ] || "$here/../headless.sh" shot "${XMN_SHOT%.png}-$1.png"; }
key() { printf 'key %s 1\nsleep 50\nkey %s 0\nsleep 50\n' "$1" "$1" | "$feeder"; }
count() { grep -c "$1" "$work/log"; }
more() { [ "$(count "$1")" -gt "$2" ]; }

wait_for 120 grep -q 'script: READY' "$work/log" || fail "the menu did not come"
shot start

before=$(count "game's picture changes to")
kwin 'w.frameGeometry = {x: 20, y: 20, width: 900, height: 700};'
wait_for 20 more "game's picture changes to" "$before" || fail "the game's picture did not follow a new window size"
size=$(grep -oE 'the window has [0-9x]+' "$work/log" | tail -1 | grep -oE '[0-9]+x[0-9]+')
grep -q "game's picture changes to $size" "$work/log" || fail "window $size, but $(grep "picture changes" "$work/log" | tail -1)"
echo "PASS resize: window and game's picture $size"
# Many sizes in a row, as while dragging an edge.
kwin 'for (let i = 0; i < 60; ++i) w.frameGeometry = {x: 20, y: 20, width: 600 + 9 * i, height: 400 + 5 * i};'
sleep 2
kill -0 $pid 2>/dev/null || fail "the program ended while the size changed"
shot resized

lost=$(count 'focus lost') gained=$(count 'focus gained')
kwin 'w.minimized = true;'
wait_for 10 more 'focus lost' "$lost" || fail "minimising was not noticed"
busy() { awk '{print $14 + $15}' "/proc/$pid/stat"; }
one=$(busy); sleep 2; two=$(busy)
kwin 'w.minimized = false; workspace.activeWindow = w;'
wait_for 10 more 'focus gained' "$gained" || fail "restoring was not noticed"
echo "PASS minimise and restore: $(((two - one) / 2)) % of one core while minimised"

key 68                                                # F10
sleep 1
shot overlay
key 68
key 88                                                # F12
wait_for 15 grep -q 'screenshot .*png$' "$work/log" || fail "no screenshot"
file=$(find "$work/d/screenshots" -name '*.png' | head -1)
[ -s "$file" ] || fail "the screenshot is empty"
[ -z "${XMN_SHOT:-}" ] || cp "$file" "${XMN_SHOT%.png}-f12.png"
echo "PASS overlay key and screenshot: $(file -b "$file" | cut -d, -f2)"

before=$(count "game's picture changes to")
key 87                                                # F11
wait_for 20 more "game's picture changes to" "$before" || fail "full screen did not change the picture"
sleep 1
shot full
echo "PASS full screen: $(grep -oE 'the window has [0-9x]+' "$work/log" | tail -1)"

! grep -E ' error |device.*lost' "$work/log" >&2 || fail "errors in the log"
kill -TERM $pid
wait $pid
status=$?
[ $status = 0 ] || fail "exit status $status"
echo "PASS exit"
