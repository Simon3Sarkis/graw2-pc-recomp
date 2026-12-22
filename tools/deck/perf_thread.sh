#!/bin/bash
# On the Deck, started by run_native.sh when the input script has a "phase: perf" line: from that line on, samples the
# SDK's command thread for 12 s (user code only) with SteamOS's own perf. Result: runs/<name>.perf.txt, self time by
# function, then the same with callers.
# Usage: perf_thread.sh <name> <thread name's start>
cd "$(dirname "$0")/../.." || exit 1
NAME="$1"; THREAD="${2:-GPU_Commands}"
for i in $(seq 1 400); do
  LOG=$(find logs "userdata-$NAME" -maxdepth 2 -name "*.log" -mmin -10 2>/dev/null | xargs -r ls -t | head -1)
  [ -n "$LOG" ] && grep -q "phase: perf" "$LOG" && break
  sleep 1
done
TID=$(for p in $(pgrep '^graw2'); do for t in /proc/$p/task/*; do echo "${t##*/} $(cat "$t/comm")"; done; done | grep " $THREAD" | head -1 | cut -d' ' -f1)
[ -n "$TID" ] || { { echo "no thread $THREAD"; pgrep -l '^graw2'; ps -eLo pid,lwp,comm | grep -i gpu; } > "runs/$NAME.perf.txt"; exit 1; }
perf record -q -e cycles:u -F 1500 --call-graph fp -t "$TID" -o "/tmp/$NAME.perf" -- sleep 12 > /dev/null 2>&1
{ perf report --stdio --no-children -g none --percent-limit 0.3 -i "/tmp/$NAME.perf" 2>/dev/null | grep -v "^$"
  echo "== callers"; perf report --stdio --no-children -g caller,0.5,callee --max-stack 4 --percent-limit 1.5 -i "/tmp/$NAME.perf" 2>/dev/null | grep -v "^$" | head -300
} > "runs/$NAME.perf.txt"
rm -f "/tmp/$NAME.perf"
