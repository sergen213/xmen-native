#!/usr/bin/env bash
# Static analysis with clang-tidy and the checks in .clang-tidy.
#
# Usage: scripts/analyse.sh [--build DIR] [--jobs N] [SOURCE...]
#   --build DIR   configured build folder (default: build/linux-release, configured when missing)
#   SOURCE        files to check (default: every C++ file below src and tools that the build compiles)
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
build=build/linux-release jobs=$(nproc) files=()
while (($#)); do
    case $1 in
        --build) build=${2:?}; shift 2 ;;
        --jobs) jobs=${2:?}; shift 2 ;;
        -h | --help) sed -n '2,/^set /{/^set /d;s/^# \{0,1\}//;p}' "$0"; exit 0 ;;
        -*) echo "unknown option: $1 (see --help)" >&2; exit 2 ;;
        *) files+=("$(realpath "$1")"); shift ;;
    esac
done
[[ -f $build/compile_commands.json ]] || cmake --preset linux-release -B "$build" >/dev/null
if ((!${#files[@]})); then
    mapfile -t files < <(python3 - "$build/compile_commands.json" "$PWD" <<'P'
import json, sys
root = sys.argv[2]
names = {entry["file"] for entry in json.load(open(sys.argv[1]))}
print("\n".join(sorted(n for n in names if n.startswith((root + "/src/", root + "/tools/")) and n.endswith(".cpp"))))
P
    )
fi
((${#files[@]})) || { echo "analyse: nothing to check" >&2; exit 1; }
# Generated headers of Qt and Wayland come from targets of the build.
# The build folder is usually one of GCC: Qt asks for an option there that Clang does not have, and only a build with Clang gets the
# limit for work at compile time from CMakeLists.txt.
printf '%s\0' "${files[@]}" | xargs -0 -n 1 -P "$jobs" clang-tidy -p "$build" --quiet --removed-arg=-mno-direct-extern-access \
    --extra-arg=-Wno-unknown-warning-option --extra-arg=-fconstexpr-steps=100000000
echo "analyse: ${#files[@]} files, no findings"
