#!/bin/bash
# Keyboard, mouse and controller through the whole way from the compositor and SDL into the game: in the options the controller opens the page for keys, the
# mouse picks "Forward" of Nightcrawler and T becomes its key. In the next mission T must then move him, W must not, and the stick must again.
#
#   scripts/headless.sh --size 1280x960 scripts/tests/rebind.sh BUILD_DIR GAME_DIR SAVES OUTPUT_DIR [program options...]
#
# SAVES: folder of saved games whose next mission is played by Nightcrawler (09-AlkNCC). XMN_PORT chooses the functions as usual. The settings stay in
# OUTPUT_DIR/config, so that two runs can be compared. Exit status: 0 all is right, 1 otherwise, 77 when a program or the input tools are missing.
set -u
build=$1 game=$2 saves=$3 work=$4
shift 4
here=$(dirname "$(realpath "$0")")
program=${XMN_PROGRAM:-$(find "$build" -name xmen-native -type f -perm -u+x | head -1)}
feeder=$(find "$build" -name xmn-fake-input -type f | head -1)
pad=$(find "$build" -name 'libxmn-fake-pad.so' | head -1)
if [ -z "$program" ] || [ -z "$feeder" ] || [ -z "$pad" ]; then echo "rebind: xmen-native, xmn-fake-input or xmn-fake-pad is missing in $build" >&2; exit 77; fi
mkdir -p "$work/data/saves" "$work/config"
cp -r "$saves/." "$work/data/saves/"
touch "$work/log"
mkfifo "$work/pad"
{
    printf 'limit 600\nwait_state menu\nwait_steps 300\nlog TICK\n'
    for _ in {1..30}; do printf 'wait_steps 100\nlog TICK\n'; done
    printf 'wait_state play\nwait_steps 150\n'
    for part in T W STICK; do printf 'log BEFORE %s\nstate\nlog HOLD %s\nwait_steps 90\nlog RELEASE %s\nstate\nwait_steps 90\n' $part $part $part; done
    echo quit
} >"$work/script"
export XDG_STATE_HOME=$work/state XDG_CACHE_HOME=${XDG_CACHE_HOME:-$work/cache}
XMN_FAKE_PAD=$work/pad LD_PRELOAD=$(realpath "$pad") "$program" --game-dir "$game" --config-dir "$work/config" --data-dir "$work/data" --log-level debug \
    --skip-launcher --borderless --no-movies --classic --script "$work/script" --output-dir "$work" "$@" 2>"$work/log" &
pid=$!
fail() { echo "FAIL $*" >&2; tail -n "${XMN_LINES:-15}" "$work/log" >&2; kill -TERM $pid 2>/dev/null; wait $pid; exit 1; }
wait_for() { until [ "$(grep -c "script: $1" "$work/log")" -ge "$2" ]; do kill -0 $pid 2>/dev/null || fail "the program ended before $1 $2"; sleep 0.05; done; }
ticks=1
settle() { ticks=$((ticks + 1)); [ -z "${XMN_SHOTS:-}" ] || "$here/../headless.sh" shot "$work/$ticks.png"; wait_for TICK $ticks; }
exec 3> >("$feeder")                                   # one for the whole run: the desktop lets go of the keys of a feeder that ends
send() { printf '%s\n' "$@" "sleep 1" >&3; }
key() { send "key $1 1" "sleep 250" "key $1 0"; settle; }
button() { echo "button $1 1" >"$work/pad"; sleep 0.5; echo "button $1 0" >"$work/pad"; settle; }
enter=28 escape=1 up=103 down=108 right=106 t=20 w=17

wait_for TICK 1
key $enter; settle; settle; settle                    # the profile
key $down; button a                                   # options
key $down; key $down; button a; settle                # controls
key $up; key $right                                   # Nightcrawler
send "move 672 412" "sleep 200" "down left" "sleep 80" "up left"; settle
key $t
key $escape; settle; key $escape; settle; settle; key $up                     # back to the main menu, select mission
key $enter; settle; key $enter; settle; key $enter; key $enter
hold() { # part, commands for down and up
    wait_for "HOLD $1" 1; eval "$2"; wait_for "RELEASE $1" 1; eval "$3"
}
hold T "send 'key $t 1'" "send 'key $t 0'"
hold W "send 'key $w 1'" "send 'key $w 0'"
hold STICK "echo 'axis lefty 1' >'$work/pad'" "echo 'axis lefty 0' >'$work/pad'" # back: T has brought him to a wall
exec 3>&-
wait $pid || fail "exit status $?"
rm "$work/pad"
python3 - "$work/log" <<'P'
import math, re, sys
places, part, result = {}, None, 0
for line in open(sys.argv[1], errors="replace"):
    if m := re.search(r"script: (BEFORE|RELEASE) (\w+)", line): part = m.group(2)
    elif part and (m := re.search(r"position (\S+) (\S+) (\S+)", line)): places.setdefault(part, []).append([float(v) for v in m.groups()])
for part, moves in (("T", True), ("W", False), ("STICK", True)):
    before, after = places[part][:2]
    way = math.dist(before, after)
    good = way > 1 if moves else way < 0.1
    result |= not good
    print("PASS" if good else "FAIL", f"{part}: moved {way:.2f} m")
sys.exit(result)
P
