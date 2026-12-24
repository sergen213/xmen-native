#!/bin/bash
# Runs the original game under Wine in a private, invisible session. Development reference only.
#
#   scripts/reference/run.sh setup                 creates the game copy, the tools and the Wine prefix, starts nothing
#   scripts/reference/run.sh <scenario>...         plays scripts/reference/scenarios/<scenario>.txt, or a
#                                                  file below scripts/ or .local/Reference
#   scripts/reference/run.sh live [name]           takes commands from .local/Reference/captures/<name>/live.txt as they
#                                                  are appended to it; answers are in events.log beside it
#   scripts/reference/run.sh exec <command>...     any command inside the sandbox
#
#   XMN_REF_SCREEN=WxH    size of the private screen and of the game's picture (default 1024x768)
#   XMN_REF_GPU=1         draw with the graphics card, through scripts/gpu.sh; otherwise Mesa's llvmpipe
#   XMN_REF_KEEP=1        keep settings and saves of the run before
#   XMN_REF_SAVE=NAME     saved game for a live session, like "#@ save" in a scenario
#   XMN_REF_NAME=NAME     another working copy and prefix (.local/Reference/NAME), for a parallel run
#   XMN_REF_RECORD=FILE   records what the private sink plays: raw 32 bit floats, stereo, 48000 Hz; below .local/Reference
#   XMN_REF_NO_AUDIO=1    no sound device; otherwise the sound ends in a private null sink
#   XMN_REF_OUT=FOLDER    subfolder of .local/Reference/captures for the results
#   XMN_PROBE_PACE=MS     at least this long between two pictures
#   WINEDEBUG=...         Wine's own trace, into wine.log of the capture
#
# The sandbox (bwrap) has no network and does not show the home directory. It sees the project's scripts read-only and
# .local/Reference writable. The game gets an X screen of its own (rootful Xwayland inside scripts/headless.sh).
set -euo pipefail
here=$(dirname "$(realpath "${BASH_SOURCE[0]}")")
root=$(realpath "$here/../..")
base=$root/.local/Reference
name=${XMN_REF_NAME:-}
export XMN_REF_GAME=$base/${name:+$name/}game
export WINEPREFIX=$base/${name:+$name/}prefix
export XMN_REF_SCREEN=${XMN_REF_SCREEN:-1024x768}
program_hash=444ddaa60ee7

[ $# -gt 0 ] || { sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0" >&2; exit 2; }
for tool in wine bwrap Xwayland i686-w64-mingw32-g++; do
    command -v "$tool" >/dev/null || { echo "reference: $tool is not installed" >&2; exit 77; }
done

create_game() {
    [ -f "$root/.local/game/X-Men/Xmen.exe" ] || { echo "reference: the extracted game is missing" >&2; exit 77; }
    rm -rf "$XMN_REF_GAME.new"
    mkdir -p "$(dirname "$XMN_REF_GAME")"
    cp -r --reflink=auto "$root/.local/game/X-Men" "$XMN_REF_GAME.new"
    chmod -R u+w "$XMN_REF_GAME.new"
    mv "$XMN_REF_GAME.new" "$XMN_REF_GAME"
}

build_tools() {
    local source=$here/probe tools=$base/tools flags
    [ "$tools/launch.exe" -nt "$source/launch.cpp" ] && [ "$tools/probe.dll" -nt "$source/probe.cpp" ] &&
        [ "$tools/probe.dll" -nt "$source/interfaces.py" ] && [ "$tools/probe.dll" -nt "$root/src/app/state_trace.h" ] && return
    mkdir -p "$tools"
    python3 "$source/interfaces.py" /usr/i686-w64-mingw32/include > "$tools/interfaces.inc"
    flags=(-std=c++23 -O2 -Wall -Wextra -Wno-cast-function-type -mstackrealign -static -I"$tools")
    i686-w64-mingw32-g++ "${flags[@]}" -shared -o "$tools/probe.dll" "$source/probe.cpp" -ldxguid
    i686-w64-mingw32-g++ "${flags[@]}" -o "$tools/launch.exe" "$source/launch.cpp"
}

if [ -z "${XMN_REF_INNER:-}" ]; then
    mkdir -p "$base/captures" "$WINEPREFIX"
    exec 8>"$WINEPREFIX.lock"
    flock -w 900 8 || { echo "reference: the prefix is in use" >&2; exit 1; }
    build_tools
    [ -d "$XMN_REF_GAME" ] || create_game
    [ -d "$base/saves/supplied" ] || [ ! -d "$root/.local/extra/u-xtounl/Save" ] || {
        mkdir -p "$base/saves"
        cp -r "$root/.local/extra/u-xtounl/Save" "$base/saves/supplied"
        chmod -R u+w "$base/saves/supplied"
    }
    [[ $(sha256sum "$XMN_REF_GAME/Xmen.exe") == "$program_hash"* ]] ||
        { echo "reference: Xmen.exe is not the supplied program" >&2; exit 1; }
    export XMN_REF_INNER=session XMN_REF_CWD=$PWD XMN_REF_RUN=$$-$RANDOM
    wrapper=()
    if [ -n "${XMN_REF_GPU:-}" ]; then
        wrapper=("$root/scripts/gpu.sh")
    else
        export LIBGL_ALWAYS_SOFTWARE=1 GALLIUM_DRIVER=llvmpipe __GLX_VENDOR_LIBRARY_NAME=mesa
        export __EGL_VENDOR_LIBRARY_FILENAMES=/usr/share/glvnd/egl_vendor.d/50_mesa.json
    fi
    # A control group of its own: otherwise builds that run beside it in the same group starve the game.
    systemd-run --user --scope -q true 2>/dev/null && wrapper+=(systemd-run --user --scope -q)
    # Programs of the private session can outlive a run that is stopped from outside. Find them by the marker of this run.
    finish() {
        trap - EXIT INT TERM
        set +e
        local environ
        for environ in /proc/[0-9]*/environ; do
            grep -qzx "XMN_REF_RUN=$XMN_REF_RUN" "$environ" 2>/dev/null && kill -9 "$(basename "$(dirname "$environ")")" 2>/dev/null
        done
    }
    trap finish EXIT
    trap 'exit 143' INT TERM
    status=0
    "${wrapper[@]}" "$root/scripts/headless.sh" --size 2048x1200 -- "$0" "$@" 8>&- &
    wait $! || status=$?
    exit "$status"
fi

if [ "$XMN_REF_INNER" = session ]; then
    [ -n "${XMN_HEADLESS_ID:-}" ] && [ "$XMN_HEADLESS_ID" != offscreen ] || { echo "reference: no private session" >&2; exit 77; }
    devices=()
    [ -z "${XMN_REF_GPU:-}" ] || for node in /dev/dri /dev/nvidia*; do [ -e "$node" ] && devices+=(--dev-bind "$node" "$node"); done
    export XMN_REF_INNER=sandbox
    exec bwrap --unshare-all --die-with-parent --cap-drop ALL \
        --ro-bind /usr /usr --ro-bind /etc /etc --ro-bind /sys /sys --ro-bind-try /opt /opt \
        --symlink usr/bin /bin --symlink usr/bin /sbin --symlink usr/lib /lib --symlink usr/lib /lib64 \
        --proc /proc --dev /dev "${devices[@]}" --tmpfs /tmp --dir /tmp/home \
        --bind "$XDG_RUNTIME_DIR" "$XDG_RUNTIME_DIR" --ro-bind "$root/scripts" "$root/scripts" --bind "$base" "$base" \
        --setenv HOME /tmp/home --setenv USER player --unsetenv XDG_CONFIG_HOME --unsetenv XDG_DATA_HOME --unsetenv XDG_CACHE_HOME \
        --unsetenv XDG_STATE_HOME --unsetenv DISPLAY --unsetenv DBUS_SESSION_BUS_ADDRESS --unsetenv XAUTHORITY \
        --chdir "$base" "$here/run.sh" "$@"
fi

# winebus and wineusb look for devices that the sandbox hides, for up to a minute.
# msvcr71: the C runtime that the game brings along. Wine's own one rounds acos, sin and others differently.
export WINEDLLOVERRIDES="msvcr71=n;winemenubuilder.exe,mscoree,mshtml,winebus.sys,wineusb.sys,winebth.sys=d"

mkdir -p -m 1777 /tmp/.X11-unix
Xwayland -displayfd 6 -geometry "$XMN_REF_SCREEN" -ac -noreset 6>/tmp/display 2>/tmp/xwayland.log &
for _ in {1..400}; do [ -s /tmp/display ] && break; sleep 0.05; done
[ -s /tmp/display ] || { cat /tmp/xwayland.log >&2; echo "reference: no X server" >&2; exit 77; }
DISPLAY=:$(tr -d '\n' < /tmp/display)
export DISPLAY
export XMN_REF_WAYLAND=$WAYLAND_DISPLAY      # for "exec" with xmen-native
unset WAYLAND_DISPLAY

# A private PipeWire whose only device is a null sink. The policy profile keeps WirePlumber off real hardware.
if [ -z "${XMN_REF_NO_AUDIO:-}" ] && command -v pipewire-pulse >/dev/null; then
    pipewire >/tmp/pipewire.log 2>&1 &
    for _ in {1..200}; do [ -S "$XDG_RUNTIME_DIR/pipewire-0" ] && break; sleep 0.05; done
    { wireplumber --profile=policy & pipewire-pulse & } >>/tmp/pipewire.log 2>&1
    # Wine's sound driver hangs for minutes when it meets a server without a sink, so wait for ours.
    ready=
    for _ in {1..200}; do
        pactl list short sinks 2>/dev/null | grep -q xmnref ||
            pactl load-module module-null-sink sink_name=xmnref rate=48000 channels=2 >/dev/null 2>&1 || true
        pactl set-default-sink xmnref 2>/dev/null || true
        [ "$(pactl get-default-sink 2>/dev/null)" = xmnref ] && { ready=1; break; }
        sleep 0.05
    done
    [ -n "$ready" ] || { cat /tmp/pipewire.log >&2; echo "reference: no sound server" >&2; exit 77; }
fi

if [ -n "${XMN_REF_RECORD:-}" ]; then
    parec -d xmnref.monitor --format=float32le --rate=48000 --channels=2 --latency-msec=20 > "$XMN_REF_RECORD" 2>/dev/null &
fi

if [ ! -f "$WINEPREFIX/system.reg" ]; then
    WINEDEBUG=-all wineboot -i >/dev/null 2>&1
    WINEDEBUG=-all wineserver -w
    python3 "$here/quiet_services.py" "$WINEPREFIX/system.reg" >/dev/null
    # Wine links the user folders to the home directory: replace every such link by a plain directory.
    find "$WINEPREFIX/drive_c/users" -maxdepth 2 -type l | while read -r link; do rm "$link"; mkdir "$link"; done
    rm -f "$WINEPREFIX/dosdevices/z:"
    ln -s "$base" "$WINEPREFIX/dosdevices/z:"
fi

WINEDEBUG=-all wineserver -p      # stays between the programs of one session
status=0
case $1 in
    setup) ;;
    exec) shift; "$@" || status=$? ;;
    *) python3 "$here/xmnref.py" "$@" || status=$? ;;
esac
WINEDEBUG=-all wineserver -k 2>/dev/null || true
WINEDEBUG=-all wineserver -w 2>/dev/null || true     # it writes the registry last; the sandbox would kill it
exit "$status"
