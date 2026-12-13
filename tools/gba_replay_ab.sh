#!/bin/bash
# gba_replay_ab.sh -- two host builds over every recording: the same machine
# state (REC/hash) and the same pictures (REC/pix, a running hash of every
# rendered frame) or not.
#
#   tools/gba_replay_ab.sh <reference host binary> <new host binary> <replays dir> [frames] [jobs]
#
# <replays dir>: one directory per game holding g.gba (or a link to it) and
# g.rec (e.g. ~/retro/gba_replays). Each run replays g.rec from power-on to
# frame <frames> (default 6000; past the recording's end the pad is idle, the
# same for both), unthrottled, windowless and silent, REC/hash every 120
# frames. Prints per game SAME, or DIFFERS with the first differing line.
# GBA_AB_TIMEOUT (default 120 s) per run.
set -u
REF=$(readlink -f "${1:?reference binary}"); NEW=$(readlink -f "${2:?new binary}")
DIR=$(readlink -f "${3:?replays dir}"); FRAMES=${4:-6000}; JOBS=${5:-6}
T=$(mktemp -d)
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy GBA_FAST=1 GBA_REPLAY=1 GBA_EXIT_FRAME="$FRAMES" REF NEW T
one() {
  local g; g=$(basename "$1")
  (cd "$1" && timeout "${GBA_AB_TIMEOUT:-120}" "$REF" g.gba 2>/dev/null | grep -a -E "^REC/(hash|pix)" > "$T/$g.ref")
  (cd "$1" && timeout "${GBA_AB_TIMEOUT:-120}" "$NEW" g.gba 2>/dev/null | grep -a -E "^REC/(hash|pix)" > "$T/$g.new")
  local n; n=$(wc -l < "$T/$g.ref")
  if [ "$n" -eq 0 ]; then
    printf '%-12s NO OUTPUT\n' "$g"
  elif cmp -s "$T/$g.ref" "$T/$g.new"; then
    printf '%-12s SAME (%d lines)\n' "$g" "$n"
  else
    printf '%-12s DIFFERS: %s\n' "$g" "$(diff "$T/$g.ref" "$T/$g.new" | grep -m1 '^>' | cut -c1-90)"
  fi
}
export -f one
for d in "$DIR"/*/; do
  [ -f "$d/g.rec" ] && [ -e "$d/g.gba" ] && echo "${d%/}"
done | xargs -P "$JOBS" -I{} bash -c 'one "$@"' _ {} | sort
rm -rf "$T"
