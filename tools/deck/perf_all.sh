#!/bin/bash
# On the Deck, started by run_native.sh when the input script has a "phase: perf" line: where the processor's time goes, by
# thread and function, from that line on. 40 s in all, so the phase has to last 45:
#   12 s  each thread's running time, kernel share and time spent waiting for a free core (/proc, no sampling: the true costs)
#   15 s  samples of all threads (user code of our own process only: no setting of the Deck changes; perf is part of SteamOS)
#    8 s  the same with callers, fewer samples
# The reports are made after the game has ended. Result: runs/<name>.threads.txt, .perf.txt, .callers.txt; the samples stay in
# runs/<name>.perf.data and .callers.data until the reports have been read. Usage: perf_all.sh <name>
# (perf's sort key "pid" gives thread number and name.)
cd "$(dirname "$0")/../.." || exit 1
NAME="$1"; R="runs/$NAME"
for i in $(seq 1 480); do
  LOG=$(find logs "userdata-$NAME" -maxdepth 2 -name "*.log" -mmin -10 2>/dev/null | xargs -r ls -t | head -1)
  [ -n "$LOG" ] && grep -q "phase: perf" "$LOG" && break
  sleep 1
done
P=$(pgrep -x graw2_campaign | head -1)
[ -n "$P" ] || { echo "no game" > "$R.threads.txt"; exit 1; }
snap() {  # tid, running ns, waiting for a core ns, user ticks, kernel ticks, name
  for t in /proc/"$P"/task/*; do
    a=$(cut -d' ' -f1,2 "$t/schedstat" 2>/dev/null) && b=$(sed 's/.*) //' "$t/stat" 2>/dev/null | cut -d' ' -f12,13) || continue
    echo "${t##*/} $a $b $(tr ' ' _ < "$t/comm" 2>/dev/null)"
  done
}
sleep 2
T0=$(date +%s.%N); A=$(snap); sleep 12; B=$(snap); T1=$(date +%s.%N)
{ echo "seconds $(awk -v a="$T0" -v b="$T1" 'BEGIN{printf "%.3f", b-a}') from $(date -d "@$T0" +%T.%3N) to $(date -d "@$T1" +%T.%3N)"
  awk 'NR==FNR{r[$1]=$2; w[$1]=$3; u[$1]=$4; s[$1]=$5; next} ($1 in r){printf "%s %.3f %.3f %d %d %s\n", $1, ($2-r[$1])/1e6, ($3-w[$1])/1e6, $4-u[$1], $5-s[$1], $6}' <(echo "$A") <(echo "$B") | sort -k2 -rn
} > "$R.threads.txt"
perf record -q -e cycles:u -F 997 -p "$P" -o "$R.perf.data" -- sleep 15 > "$R.perf.log" 2>&1
perf record -q -e cycles:u -F 97 --call-graph dwarf,16384 -p "$P" -o "$R.callers.data" -- sleep 8 >> "$R.perf.log" 2>&1
while kill -0 "$P" 2>/dev/null; do sleep 1; done
{ echo "== threads"; timeout 90 perf report -i "$R.perf.data" --stdio --sort pid --percent-limit 0.3
  echo "== thread, library, function"; timeout 150 perf report -i "$R.perf.data" --stdio --no-inline --sort pid,dso,sym --percent-limit 0.05
} 2>> "$R.perf.log" | grep -v "^$" | head -900 > "$R.perf.txt"
timeout 200 perf report -i "$R.callers.data" --stdio --no-inline --no-children -g caller,0.5,callee --max-stack 6 --sort pid,sym --percent-limit 0.6 2>> "$R.perf.log" |
  grep -v "^$" | head -2500 > "$R.callers.txt"
