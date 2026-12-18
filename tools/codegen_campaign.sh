#!/bin/sh
# Campaign codegen (YETI exe + AI DLL): tools/codegen_campaign.sh <log>
cd "$(dirname "$0")/../campaign" || exit 1
../third_party/rexglue-sdk/out/win-amd64/rexgluerd.exe --force codegen graw2_campaign_manifest.toml > "$1" 2>&1
rc=$?
sed -i 's/\x1b\[[0-9;]*m//g' "$1"
grep -E "Unresolved|cannot seal|ERROR|error|Codegen summary|start |done " "$1" | grep -v "no CallTarget" | sort | uniq
exit $rc
