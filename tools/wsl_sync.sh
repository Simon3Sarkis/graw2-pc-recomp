#!/bin/bash
# Sync the GRAW 2 checkout into the WSL build tree for the native Linux build (Steam Deck), as the other ports do.
# Usage (from Windows): wsl -d Ubuntu-24.04 -u root -- bash "/mnt/f/Xbox 360 Recomps/GRAW2/tools/wsl_sync.sh"
# Copies the sources, config, codegen output and manifests; of the game only the three program images (the codegen
# step's inputs), never the rest of game/, work, builds or dist. The tree stays inside WSL.
set -eu
SRC="$(cd "$(dirname "$0")/.." && pwd)/"
DST=/root/graw2/
mkdir -p "$DST/game"
rsync -a --delete --out-format='%n' --exclude '/game' --exclude '/work/' --exclude '/out/' --exclude '/campaign/out/' --exclude '/dist/' \
  --exclude '/third_party/rexglue-sdk/out/' --exclude '*.iso' --exclude '.git/' "$SRC" "$DST" > /tmp/graw2_synced
# A file edited while the last build ran keeps its Windows time, older than the object that build made from the old
# copy, and ninja skips it (it did on 2026-12-21): every file copied now counts as new.
while IFS= read -r f; do [ -f "$DST$f" ] && touch -c "$DST$f"; done < /tmp/graw2_synced
rsync -a "$SRC/game/default.xex" "$SRC/game/Yeti_Final_Xenon.xex" "$SRC/game/AI_X360_F.xex" "$DST/game/"
du -sh "$DST"
