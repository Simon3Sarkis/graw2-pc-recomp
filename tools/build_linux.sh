#!/bin/bash
# Build both programs natively for Linux, inside WSL (tree /root/graw2, synced by tools/wsl_sync.sh):
#   wsl -d Ubuntu-24.04 -u root -- bash /root/graw2/tools/build_linux.sh [jobs]
# Low priority. The SDK's libraries end up in third_party/rexglue-sdk/out/linux-amd64.
set -eu
cd "$(dirname "$0")/.."
JOBS="${1:-4}"
for p in . campaign; do
  ( cd "$p"
    [ -f out/build/linux-amd64-relwithdebinfo/build.ninja ] || nice -n 19 cmake --preset linux-amd64-relwithdebinfo
    nice -n 19 cmake --build out/build/linux-amd64-relwithdebinfo --parallel "$JOBS" )
done
ls -la out/build/linux-amd64-relwithdebinfo/graw2 campaign/out/build/linux-amd64-relwithdebinfo/graw2_campaign
