#!/usr/bin/env bash
# Runs the original game (or its setup) under Wine from the working folder made by
# tools/make_gamedir.sh, with the recorder.
#
# Usage: tools/run.sh [game|setup] [game arguments, e.g. load3]
#
# Environment:
#   IG2_GAMEDIR    working game folder (default run/game)
#   WINEPREFIX     Wine prefix (default run/prefix, created on first use)
#   IG2_DESKTOP    Wine virtual desktop size (default 1024x768; "off" = none)
#   IG2REC_*       recorder settings, see recorder/ig2rec.c
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
game="${IG2_GAMEDIR:-$root/run/game}"
export WINEPREFIX="${WINEPREFIX:-$root/run/prefix}"
export WINEDEBUG="${WINEDEBUG:--all}"
desktop="${IG2_DESKTOP:-1024x768}"
what="${1:-game}"
[ $# -gt 0 ] && shift

command -v wine >/dev/null || { echo "wine is not installed" >&2; exit 1; }
[ -f "$game/ig2nt.exe" ] || { echo "no working game folder at $game: run tools/make_gamedir.sh" >&2; exit 1; }
if [ -f "$root/build/binkw32.dll" ] && [ "$root/build/binkw32.dll" -nt "$game/binkw32.dll" ]; then
  cp -f "$root/build/binkw32.dll" "$game/binkw32.dll"
fi

cd "$game"
case "$what" in
  setup) exec wine setup.exe "$@" ;;
  game)
    if [ "$desktop" = off ]; then
      exec wine ig2nt.exe "$@"
    else
      exec wine explorer "/desktop=ig2,$desktop" ig2nt.exe "$@"
    fi
    ;;
  *) echo "usage: $0 [game|setup] [args...]" >&2; exit 2 ;;
esac
