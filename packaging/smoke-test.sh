#!/usr/bin/env bash
# Starts an AppImage in a clean system that has none of the bundled libraries, only what a desktop provides.
#
# Usage: packaging/smoke-test.sh [options] IMAGE.AppImage
#   --engine podman|docker|bwrap   (default: the first one that is installed)
#   --system ubuntu-24.04|leap-15.6   system in the box (default: ubuntu-24.04). openSUSE Leap 15.6 has glibc 2.38, the
#                   oldest that an image from build-in-container.sh supports
#   --media PATH    your disc image, archive or game folder. The test then imports it, verifies the installation, runs the
#                   self-test on it, and starts the menu and a level without a display, and lets the editor draw that level (scripts/tests/{menu,level}.txt)
#   --out DIR       where pictures and logs go  (default: build/smoke-test)
#
# Always checked: the programs find their libraries, --version works, 32-bit code runs, Vulkan and OpenGL draw with Mesa's
# software drivers, and the launcher keeps running on Qt's offscreen platform. No window opens and no sound plays.
# bwrap needs one earlier run of build-in-container.sh and keeps the base systems in the same cache. All need network access for the desktop libraries.
set -euo pipefail
root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
engine='' media='' system=ubuntu-24.04 out=$root/build/smoke-test image=''
while (($#)); do
    case $1 in
        --engine) engine=${2:?}; shift 2 ;;
        --system) system=${2:?}; shift 2 ;;
        --media) media=$(realpath "${2:?}"); shift 2 ;;
        --out) out=$(realpath -m "${2:?}"); shift 2 ;;
        -h | --help) sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0"; exit 0 ;;
        -*) echo "unknown option: $1 (see --help)" >&2; exit 2 ;;
        *) image=$(realpath "$1"); shift ;;
    esac
done
case $system in # the box must have exactly this glibc, or the test would prove something else
    ubuntu-24.04) glibc=2.39 container=ubuntu:24.04 base=ubuntu-base-24.04.5-base-amd64.tar.gz
        url=https://cdimage.ubuntu.com/ubuntu-base/releases/24.04/release/$base
        sum=e77b6f10c2590cef872b33ee9f635a0e3fd1f57fb074c0e52b5c7f56147a0c86 ;;
    leap-15.6) glibc=2.38 container=registry.opensuse.org/opensuse/leap:15.6
        base=opensuse-leap-image.x86_64-15.6.0-lxc-Build19.146.tar.xz
        url=https://download.opensuse.org/distribution/leap/15.6/appliances/$base
        sum=90e5eaa92ceb86a1f62f06f7400ca5ddd35c12c7768c0bdf72dc9a2d391df084 ;;
    *) echo "smoke-test: --system is ubuntu-24.04 or leap-15.6" >&2; exit 2 ;;
esac
[[ -x $image ]] || { echo "smoke-test: no executable image '$image' (see --help)" >&2; exit 1; }
[[ -z $media || -e $media ]] || { echo "smoke-test: $media does not exist" >&2; exit 1; }
if [[ -z $engine ]]; then
    for engine in podman docker bwrap none; do command -v "$engine" >/dev/null && break; done
fi
rm -rf "$out"
mkdir -p "$out"
cp "$root"/scripts/tests/{menu,level}.txt "$out"

mounts=("$image:/image.AppImage")
in_box=''
if [[ -n $media ]]; then
    in_box=/media/original/$(basename "$media")
    case ${media,,} in
        *.cue | *.iso) mounts+=("$(dirname "$media"):/media/original") ;; # these need the files beside them
        *) mounts+=("$media:$in_box") ;;
    esac
fi

# shellcheck disable=SC2016
inside='
set -eu
media=${1-} glibc=$2
fail() { echo "FAIL $*"; exit 1; }
. /etc/os-release
common="libstdc++6 libxcb1 libwayland-client0 libwayland-cursor0 libwayland-egl1 libfontconfig1 libfreetype6 libdbus-1-3"
if [ "$ID" = ubuntu ]; then
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq && apt-get install -y -qq --no-install-recommends $common libgl1 libegl1 libopengl0 \
        libx11-6 libx11-xcb1 fonts-dejavu-core libvulkan1 mesa-vulkan-drivers libgl1-mesa-dri libegl-mesa0
else
    zypper --non-interactive --gpg-auto-import-keys install --no-recommends $common libglvnd libX11-6 libX11-xcb1 dejavu-fonts \
        libvulkan1 libvulkan_lvp Mesa-dri Mesa-libEGL1
fi >/out/packages.log 2>&1 || { tail -5 /out/packages.log; fail "the desktop libraries could not be installed"; }
unset LD_PRELOAD
export HOME="/tmp/home of a user" QT_QPA_PLATFORM=offscreen SDL_AUDIO_DRIVER=dummy LIBGL_ALWAYS_SOFTWARE=1 LANG=C.UTF-8 APPIMAGE_EXTRACT_AND_RUN=1
mkdir -p "$HOME" && cd /tmp
echo "$PRETTY_NAME, $(getconf GNU_LIBC_VERSION)"
[ "$(getconf GNU_LIBC_VERSION)" = "glibc $glibc" ] || fail "expected glibc $glibc"
for tool in wine wine64 unshield 7z unrar innoextract; do ! command -v $tool || fail "$tool is not expected here"; done
/image.AppImage --appimage-extract >/dev/null
bin=/tmp/squashfs-root/usr/bin
for program in $bin/* /tmp/squashfs-root/usr/lib/qt6/plugins/*/*.so; do
    case $program in *.conf) continue ;; esac
    if ldd "$program" | grep "not found"; then fail "$program"; fi
done
echo "PASS all libraries resolve"
/image.AppImage --version
/image.AppImage --editor --version
echo "PASS --version"
status=0
timeout 8 /tmp/squashfs-root/AppRun >/out/launcher.log 2>&1 || status=$?
[ $status = 124 ] || { cat /out/launcher.log; fail "the launcher ended with status $status"; }
echo "PASS launcher keeps running (offscreen)"
"$bin/innoextract" --version >/dev/null || fail "innoextract does not run"
/image.AppImage --self-test-json /out/self-test-empty.json >/out/self-test-empty.log 2>&1 || true
passed() { grep -qE "^PASS +$2 " "$1" || { cat "$1"; fail "self-test: $2"; }; }
for name in guest_execution renderer_vulkan renderer_opengl audio_output input; do passed /out/self-test-empty.log $name; done
echo "PASS 32-bit code, both software renderers, sound and input start"
if [ -z "$media" ]; then echo "NOT TESTED import and game: no --media"; exit 0; fi

data="$HOME/.local/share/xmen-native"
status=0
/image.AppImage --import-media "$media" >/out/import.log 2>&1 || status=$?
[ $status = 0 ] || { tail -20 /out/import.log; fail "import, exit status $status"; }
echo "PASS import"
# Every call is a new process, as after a restart.
/image.AppImage --list-installations >/out/list.log 2>&1 || { cat /out/list.log; fail "--list-installations"; }
/image.AppImage --validate-installation >/out/validate.log 2>&1 || { tail -20 /out/validate.log; fail "--validate-installation"; }
/image.AppImage --verify-assets >/out/verify.log 2>&1 || { tail -20 /out/verify.log; fail "--verify-assets"; }
echo "PASS the installation is listed and verified"
state() { find "$data/installations" -type f -printf "%p %s %T@\n" | sort | sha256sum; }
before=$(state)
status=0
/image.AppImage --self-test-json /out/self-test.json >/out/self-test.log 2>&1 || status=$?
[ $status = 0 ] || { cat /out/self-test.log; fail "--self-test, exit status $status"; }
echo "PASS self-test"
play() { # name, pictures, arguments
    name=$1 pictures=$2
    shift 2
    status=0
    timeout 1200 /image.AppImage --headless --no-movies --window-size=1280x720 --script "/out/$name.txt" --output-dir "/out/$name" "$@" >"/out/$name.log" 2>&1 || status=$?
    [ $status = 0 ] || { tail -20 "/out/$name.log"; fail "$name: the game ended with status $status"; }
    for picture in $pictures; do
        [ "$(stat -c %s "/out/$name/$picture.png")" -gt 20000 ] || fail "$name: $picture.png is empty"
    done
    echo "PASS $name"
}
play menu menu
play level "start walked" --level=Statue.StatueB
game=$(sed -n "s/^  directory: //p" /out/list.log | head -1)
for renderer in vulkan opengl; do
    status=0
    timeout 600 /image.AppImage --editor --game-dir "$game" --render-level Statue.StatueB --renderer $renderer --size 1280x720 --out "/out/editor-$renderer.png" >"/out/editor-$renderer.log" 2>&1 || status=$?
    [ $status = 0 ] || { tail -20 "/out/editor-$renderer.log"; fail "editor with $renderer, exit status $status"; }
    [ "$(stat -c %s "/out/editor-$renderer.png")" -gt 20000 ] || fail "editor with $renderer: the picture is empty"
done
echo "PASS the editor draws a level with Vulkan and OpenGL"
[ "$(state)" = "$before" ] || fail "the installation was changed"
echo "PASS the installation is untouched; look at the pictures as well"
'
case $engine in
podman | docker)
    volumes=(-v "$out:/out")
    for mount in "${mounts[@]}"; do volumes+=(-v "$mount:ro"); done
    "$engine" run --rm --security-opt label=disable "${volumes[@]}" "$container" bash -c "$inside" smoke-test "$in_box" $glibc ;;
bwrap)
    base=${XMN_TOOLS_CACHE:-${XDG_CACHE_HOME:-$HOME/.cache}/xmen-native-packaging}/$base
    preload=$root/build/container/noble/usr/lib/nochown.so
    [[ -f $preload ]] || { echo "smoke-test: run build-in-container.sh --engine bwrap first" >&2; exit 1; }
    echo "$sum  $base" | sha256sum --check --status 2>/dev/null ||
        curl --fail --silent --show-error --location --proto '=https' --retry 3 -o "$base" "$url"
    echo "$sum  $base" | sha256sum --check --quiet
    clean=$(mktemp -d "$root/build/container/smoke.XXXXXX")
    trap 'chmod -R u+w "$clean"; rm -rf "$clean"' EXIT # openSUSE has read-only directories
    tar -xf "$base" -C "$clean" --no-same-owner
    cp "$preload" "$clean/usr/lib/nochown.so"
    [[ ! -d $clean/etc/apt ]] || echo 'APT::Sandbox::User "root";' >"$clean/etc/apt/apt.conf.d/99single-user"
    mkdir -p "$clean/media/original" "$clean/out"
    touch "$clean/image.AppImage"
    volumes=(--bind "$out" /out)
    for mount in "${mounts[@]}"; do volumes+=(--ro-bind "${mount%:/*}" "/${mount##*:/}"); done
    bwrap --unshare-user --unshare-pid --uid 0 --gid 0 --bind "$clean" / --proc /proc --dev /dev --tmpfs /tmp "${volumes[@]}" \
        --clearenv --setenv PATH /usr/sbin:/usr/bin:/sbin:/bin --setenv LD_PRELOAD /usr/lib/nochown.so \
        --ro-bind /etc/resolv.conf /etc/resolv.conf bash -c "$inside" smoke-test "$in_box" $glibc ;;
*) echo "smoke-test: install podman, docker or bubblewrap" >&2; exit 1 ;;
esac
