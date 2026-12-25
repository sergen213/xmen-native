#!/bin/bash
# Real compositor input against the real program: every press must arrive on the intended pixel of the game's picture, and
# Alt+Enter must change the window and the game's picture with it.
#
#   scripts/headless.sh --size WxH [--scale S] scripts/tests/real-input.sh BUILD_DIR GAME_DIR S W H [program options...]
#
# Presses the right mouse button in the first menu, which ignores it, on the corners, edges and middle of the picture. The game's
# picture must be as large as the window (no --render-size or --aspect here). $XMN_SHOT names a file for a picture of the desktop.
# Exit status: 0 all is right, 1 otherwise, 77 when the program or the input tool was not built.
set -u
build=$1 game=$2 scale=$3 width=$4 height=$5
shift 5
here=$(dirname "$(realpath "$0")")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
program=$(find "$build" -name xmen-native -type f -perm -u+x | head -1)
feeder=$(find "$build" -name xmn-fake-input -type f | head -1)
if [ -z "$program" ] || [ -z "$feeder" ]; then echo "real-input: xmen-native or xmn-fake-input is missing in $build" >&2; exit 77; fi
printf 'limit 600\nwait_state menu\nwait_steps 200\nlog READY\n' >"$work/script"
# Logs and shader caches of a test must not land among the player's own.
export XDG_STATE_HOME=$work/state XDG_CACHE_HOME=${XDG_CACHE_HOME:-$work/cache}
"$program" --game-dir "$game" --config-dir "$work/c" --data-dir "$work/d" --log-level debug --borderless --no-movies \
    --script "$work/script" --output-dir "$work" "$@" 2>"$work/log" &
pid=$!
fail() { echo "real-input: $*" >&2; tail -n "${XMN_LINES:-15}" "$work/log" >&2; kill -TERM $pid 2>/dev/null; wait $pid; exit 1; }
until grep -q 'script: READY' "$work/log"; do
    kill -0 $pid 2>/dev/null || fail "the program ended early"
    sleep 0.2
done
python3 - "$scale" "$width" "$height" "$work/expected" <<'P' | "$feeder"
import sys
scale, width, height = map(float, sys.argv[1:4])
xs = (1, width // 3, width // 2, width - 2)
ys = (1, height // 3, height // 2, height - 2)
with open(sys.argv[4], "w") as expected:
    for y in ys:
        for x in xs:
            print(f"move {(x + .5) / scale} {(y + .5) / scale}\nsleep 60\ndown right\nsleep 60\nup right\nsleep 60")
            expected.write(f"{int(x)},{int(y)}\n")
P
[ -z "${XMN_SHOT:-}" ] || "$here/../headless.sh" shot "$XMN_SHOT"
grep -oE 'button 3 down at [0-9,-]+' "$work/log" | sed 's/.* //' >"$work/got"
diff "$work/expected" "$work/got" >&2 || fail "positions differ"
echo "PASS $(wc -l <"$work/got") positions"
printf 'key 56 1\nsleep 50\nkey 28 1\nsleep 50\nkey 28 0\nsleep 50\nkey 56 0\nsleep 3000\n' | "$feeder"
grep -q 'the window has' "$work/log" || fail "Alt+Enter did not change the window"
size=$(grep -oE 'the window has [0-9x]+' "$work/log" | tail -1 | grep -oE '[0-9]+x[0-9]+')
grep -qE "game's picture changes to " "$work/log" || fail "the game's picture did not follow the window ($size)"
[ -z "${XMN_SHOT:-}" ] || "$here/../headless.sh" shot "${XMN_SHOT%.png}-window.png"
kill -0 $pid 2>/dev/null || fail "the program ended after the change"
echo "PASS Alt+Enter: window $size, $(grep -oE "game's picture changes to [0-9x]+" "$work/log" | tail -1)"
kill -TERM $pid
wait $pid
status=$?
[ $status = 0 ] || fail "exit status $status"
echo "PASS exit"
