#!/usr/bin/env bash
# Runs N replays of one script at the same time, each in its own game folder, then
# diffs each against the original recording and compares the runs with each other.
# Runs competing for the CPU make the timing differ, which a replay must not mind.
#
# Usage: tools/replay_parallel.sh N SCRIPT.rpl ORIGINAL.bin GAME-ARGS [NAME]
#   e.g. tools/replay_parallel.sh 4 SLOT2.rpl ~/ig2-recordings/.../ig2rec-....bin load2
#
# Game folders are run/replay-1..N, copied from run/game (without its recordings) on
# first use. Each run is recorded as run/replay-i/recordings/NAME-i.bin (0.6 to 2 GB).
# Exit code 0 only if every run matches the original and all runs are identical.
set -uo pipefail

n=${1:?number of replays}; script=${2:?replay script}; orig=${3:?original recording}
args=${4:?game arguments, e.g. load2}; name=${5:-par}
root=$(cd "$(dirname "$0")/.." && pwd)
src="$root/run/game"
script=$(realpath "$script"); orig=$(realpath "$orig")

for i in $(seq 1 "$n"); do
  d="$root/run/replay-$i"
  if [ ! -d "$d" ]; then
    mkdir -p "$d/recordings"
    for f in "$src"/*; do
      [ "$(basename "$f")" = recordings ] || cp -a "$f" "$d/"
    done
  fi
  rm -f "$d/recordings/$name-$i.bin"
  IG2_GAMEDIR="$d" IG2_DESKTOP=off IG2_REPLAY="$script" IG2REC_OUT="recordings\\$name-$i.bin" \
    IG2REC_MAX_MB="${IG2REC_MAX_MB:-2048}" timeout 3600 "$root/tools/run.sh" game $args \
    > "$d/recordings/$name-$i.log" 2>&1 &
  pids[$i]=$!
  # Two games setting up DirectDraw's exclusive mode at the same moment make one fail
  # (a message box that waits for a click), so the next starts only once this one has
  # loaded the save and is recording ticks.
  f="$d/recordings/$name-$i.bin"
  for _ in $(seq 1 240); do
    [ "$(stat -c %s "$f" 2>/dev/null || echo 0)" -gt 1000000 ] && break
    kill -0 "${pids[$i]}" 2>/dev/null || break
    sleep 0.5
  done
done

status=0
for i in $(seq 1 "$n"); do
  wait "${pids[$i]}"; echo "replay $i: game exit $?"
done

runs=()
for i in $(seq 1 "$n"); do
  f="$root/run/replay-$i/recordings/$name-$i.bin"
  runs+=("$f")
  echo "== replay $i: $(stat -c %s "$f" 2>/dev/null || echo missing) bytes"
  python3 "$root/tools/ig2rec.py" diff --sim "$orig" "$f" --exe "$src/ig2nt.exe" \
    --names "$root/../ig2source/names/names.csv" || status=1
done
echo "== the runs compared with each other"
python3 "$root/tools/compare_runs.py" "${runs[@]}" || status=1
exit $status
