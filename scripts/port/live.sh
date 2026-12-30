# Source it, do not run it (mcp-x64dbg exists only in the shell of the bash tool), from the top folder of the project:
#   . scripts/port/live.sh; xmen_level NAME LEVEL "GOAL"
# The original under x64dbg, straight into a level (LEVEL as Statue.StatueB; "-" = menu, no films). NAME gets its own copy (settings, saves) in
# /mnt/1TB/x64dbg/out/xmen-NAME. Sets ID to the session. The program is then stopped at 0x4496cc, before the level loads: set breakpoints,
# then `mcp-x64dbg go $ID`. The level plays about 40 s after that.
xmen_at() { local i; for i in $(seq 60); do mcp-x64dbg get_register $ID eip | grep -qi "0x$1" && mcp-x64dbg get_debugger_status $ID | grep -q 'State: paused' && return 0; sleep 0.5; done; echo "never reached $1"; return 1; }
xmen_level() {
  local S=$(realpath "${XMN_GAME_DIR:-.local/game/X-Men}") D=/mnt/1TB/x64dbg/out/xmen-$1 f T=" -noMovies"; mkdir -p "$D"
  for f in "$S"/*; do if [ -d "$f" ]; then ln -sfn "$f" "$D/$(basename "$f")"; elif [ ! -e "$D/$(basename "$f")" ]; then cp "$f" "$D/"; fi; done
  mcp-x64dbg start_session "$D/Xmen.exe" "$3" > "$D/known.txt"; ID=$(mcp-x64dbg list_sessions | sed -n "s|^\(xmen-[0-9]*\): $D/Xmen.exe.*|\1|p" | tail -1); [ -n "$ID" ] || { cat "$D/known.txt"; return 1; }
  mcp-x64dbg go $ID > /dev/null; xmen_at 775BA8 || return 1
  mcp-x64dbg execute_command $ID "bphws 4496c7, x" > /dev/null; mcp-x64dbg go $ID > /dev/null; xmen_at 4496C7 || return 1
  [ "$2" = - ] || T="$T -Level=$2"
  mcp-x64dbg write_memory $ID edx "$(printf '%s\0' "$T" | od -An -tx1 | tr -d ' \n')" > /dev/null
  mcp-x64dbg execute_command $ID "bphwc 4496c7" > /dev/null; mcp-x64dbg step_over $ID > /dev/null; xmen_at 4496CC || return 1
  echo "session $ID; what is known already: $D/known.txt"
}
