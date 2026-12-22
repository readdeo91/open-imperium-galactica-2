#!/usr/bin/env bash
# Makes a working copy of an installed Imperium Galactica 2 with the recorder in it,
# so the original install is never written to.
#
# Usage: tools/make_gamedir.sh "<game install dir>" [working dir, default run/game] [--logs]
#
# - Everything is copied except Anim/ (1.5 GB of videos, only read), which is a symlink.
# - The game's binkw32.dll is copied as binkw32_real.dll and build/binkw32.dll (the
#   recorder, which forwards every Bink call to it) takes its place.
# - --logs also writes init/config with nolog=0 and singlelog=1, so the game writes its
#   own logs (prglog.! and others; GetRandom's "R ..." lines need loglevel 3).
# Run it again after `make` to update the recorder; existing saves are kept.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
logs=0
pos=()
for a in "$@"; do
  if [ "$a" = "--logs" ]; then logs=1; else pos+=("$a"); fi
done
src="${pos[0]:?game install directory}"
dst="${pos[1]:-$root/run/game}"

[ -f "$src/ig2nt.exe" ] || { echo "no ig2nt.exe in $src" >&2; exit 1; }
[ -f "$root/build/binkw32.dll" ] || { echo "build the recorder first: make" >&2; exit 1; }

mkdir -p "$dst"
shopt -s nullglob dotglob
for f in "$src"/*; do
  name=$(basename "$f")
  case "$name" in
    Anim) [ -e "$dst/Anim" ] || ln -s "$f" "$dst/Anim" ;;
    binkw32.dll) cp -f "$f" "$dst/binkw32_real.dll" ;;
    Saves) mkdir -p "$dst/Saves"; cp -rn "$f"/. "$dst/Saves/" ;;
    *) [ -e "$dst/$name" ] || cp -r "$f" "$dst/$name" ;;
  esac
done
cp -f "$root/build/binkw32.dll" "$dst/binkw32.dll"
mkdir -p "$dst/recordings"

if [ "$logs" = 1 ]; then
  mkdir -p "$dst/init"
  printf 'nolog=0\nsinglelog=1\nloglevel=3\n' > "$dst/init/config"
fi

echo "working game folder: $dst"
[ -f "$dst/ig2.ini" ] || echo "no ig2.ini yet: run tools/run.sh setup once"
