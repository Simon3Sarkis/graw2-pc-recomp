#!/bin/bash
# Package the native Linux build as a portable folder for the Steam Deck (no Proton).
# Run inside the WSL build tree (/root/graw2, tools/wsl_sync.sh + tools/build_linux.sh):
#   bash tools/make_deck_package_linux.sh [out dir]
# Contents: graw2, graw2_campaign + its AI library, the SDK's libraries, the two .toml files (config/graw2.runtime.toml),
# portable.txt (saves in userdata/ next to the programs), tests and tools/deck. No game files: put the extracted
# game in game/ next to the programs.
set -eu
cd "$(dirname "$0")/.."
OUT="${1:-dist/graw2-deck-linux}"
B=out/build/linux-amd64-relwithdebinfo
SDK_OUT="${SDK_OUT:-third_party/rexglue-sdk/out/linux-amd64}"
rm -rf "$OUT" && mkdir -p "$OUT/runs" "$OUT/snaps" "$OUT/tests" "$OUT/tools"
cp "$B/graw2" "$B/supported-discs.json" "campaign/$B/graw2_campaign" "$OUT/"
AI=$(find "campaign/$B" -maxdepth 2 -name '*graw2_campaign_AI_X360_F*.so' | head -1)
[ -n "$AI" ] || { echo "the campaign's AI library is missing"; exit 1; }
cp "$AI" "$OUT/"
cp "$SDK_OUT"/librexruntime*.so "$SDK_OUT"/librexgpu-xenos*.so "$OUT/"
# The Linux settings replace the common ones of the same name (a name twice would make the file unreadable).
names=$(tr -d '\r' < config/graw2.linux.toml | sed -n 's/^\([a-z_0-9]*\) *=.*/\1/p' | paste -sd'|')
{ tr -d '\r' < config/graw2.runtime.toml | grep -vE "^($names) *="; tr -d '\r' < config/graw2.linux.toml; } > "$OUT/graw2.toml"
cp "$OUT/graw2.toml" "$OUT/graw2_campaign.toml"
: > "$OUT/portable.txt"
cp -r tests/input "$OUT/tests/"
cp -r tools/deck "$OUT/tools/"
echo "package: $OUT ($(du -sh "$OUT" | cut -f1))"
