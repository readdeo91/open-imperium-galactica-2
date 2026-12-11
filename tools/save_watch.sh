#!/usr/bin/env bash
# Keeps a copy of every save the game writes (autosaves in slots 23 and 24, and the
# player's own saves), outside the game folder, so a later write or a replay can never
# lose one. Runs until stopped; safe to run alongside the game.
#
# Usage: tools/save_watch.sh [SAVES_DIR] [BACKUP_DIR]
#   default SAVES_DIR  run/game/Saves
#   default BACKUP_DIR ~/ig2-recordings/saves
#
# Each new version of a file is copied once it has kept the same size and time for
# two polls (the game writes a save in one go), to BACKUP_DIR/<date>/ as
# saveN-<date>T<time>-<sha256 prefix>.sav, and listed in BACKUP_DIR/<date>/SHA256SUMS.
# A version already copied (same hash) is not copied again.
set -uo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
saves=${1:-$root/run/game/Saves}
backup=${2:-$HOME/ig2-recordings/saves}
poll=2

declare -A seen_stat stable_stat copied
mkdir -p "$backup"
# hashes already backed up (any day), so a restart does not copy them again
while read -r h _; do copied[$h]=1; done < <(cat "$backup"/*/SHA256SUMS 2>/dev/null)
echo "save_watch: watching $saves, copies in $backup ($(cat "$backup"/*/SHA256SUMS 2>/dev/null | wc -l) versions already kept)"

while :; do
    for f in "$saves"/*.sav "$saves"/*.SAV; do
        [ -f "$f" ] || continue
        st=$(stat -c '%s %Y' "$f" 2>/dev/null) || continue
        if [ "${seen_stat[$f]:-}" != "$st" ]; then
            seen_stat[$f]=$st           # changed since the last poll: wait for it to settle
            continue
        fi
        [ "${stable_stat[$f]:-}" = "$st" ] && continue
        stable_stat[$f]=$st
        h=$(sha256sum "$f" | cut -d' ' -f1)
        [ -n "${copied[$h]:-}" ] && continue
        day=$(date +%F)
        name=$(basename "$f" .sav)
        name=${name%.SAV}
        dest="$backup/$day/$name-$(date -d "@${st#* }" +%FT%H%M%S)-${h:0:12}.sav"
        mkdir -p "$backup/$day"
        if cp -p "$f" "$dest.part" && [ "$(sha256sum "$dest.part" | cut -d' ' -f1)" = "$h" ]; then
            mv "$dest.part" "$dest"
            echo "$h  $(basename "$dest")" >> "$backup/$day/SHA256SUMS"
            copied[$h]=1
            echo "save_watch: $(date +%T) kept $(basename "$dest") (${st%% *} bytes)"
        else
            rm -f "$dest.part"          # changed while copying: try again next poll
            unset 'stable_stat[$f]'
        fi
    done
    sleep "$poll"
done
