#!/bin/sh
# Run codegen for a manifest and write a plain-text log: tools/codegen.sh <manifest.toml> <log>
cd "$(dirname "$0")/.." || exit 1
./third_party/rexglue-sdk/out/win-amd64/rexgluerd.exe --force codegen "$1" > "$2" 2>&1
rc=$?
sed -i 's/\x1b\[[0-9;]*m//g' "$2"
grep -E "Unresolved|cannot seal|ERROR|error|Codegen summary" "$2" | grep -v "no CallTarget" | sort | uniq
exit $rc
