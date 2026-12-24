#!/bin/bash
# On the Deck, from the package's folder: run one GRAW 2 program with an input script, log busy threads, clocks and
# watts next to it (monitor.sh). Usage: tools/deck/run_native.sh <graw2|graw2_campaign> <name> <script> [--flags]
# Fresh user data per run (userdata-<name>); results: runs/<name>.log, runs/<name>.mon.txt, snaps/<name>/.
# Doesn't start while another game runs. LIMIT=<s> ends a run that hangs (default 420).
# Never vibrates (owner, ORDER.md 2026-12-21): the flag stands last, so nothing passed in turns it on. Tests only.
set -u
cd "$(dirname "$0")/../.." || exit 1
EXE="$1"; NAME="$2"; SCRIPT="$3"; shift 3
if ps -eo comm= | grep -E '^(SuperOdyssey|fifastreet|forza3|topspin|knights|graw)'; then echo "another game runs"; exit 76; fi
UD="$PWD/userdata-$NAME"; [ -e "$UD" ] && { echo "$UD exists; pick another name"; exit 1; }
mkdir -p "$UD" runs "snaps/$NAME"
export DISPLAY="${DISPLAY:-:0}" LD_LIBRARY_PATH="$PWD"
rm -f "runs/$NAME.mon.txt"
bash tools/deck/monitor.sh "runs/$NAME.mon.txt" 4 &
grep -q "phase: perf" "$SCRIPT" && bash tools/deck/perf_all.sh "$NAME" &
# A script with "snap do_..." lines sends keys, mouse and window sizes too (only under run_nested.sh).
grep -q "snap do_" "$SCRIPT" && bash tools/deck/post_input.sh "$NAME" > "runs/$NAME.post.txt" 2>&1 &
# With a test pad (hid_virtual_pad) the Deck's own controller stays out of it.
case " $* " in *hid_virtual_pad=*)
  export SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT="0x045e/0x02ea,0x045e/0x028e,0x054c/0x0ce6,0x054c/0x09cc,0x057e/0x2009";;
esac
START=$(date +%s)
( sleep 10; P=$(pgrep -nx "$EXE") && echo "running with: $(tr '\0' '\n' < "/proc/$P/cmdline" | grep rumble | tr '\n' ' ')" ) &
timeout "${LIMIT:-420}" "./$EXE" --input_script="$PWD/$SCRIPT" --input_script_clock_from_first_poll=true --user_data_root="$UD" \
  --cache_root="$PWD/cache" --input_script_snap_dir="$PWD/snaps/$NAME" --headless=true "$@" \
  --hid_log_rumble=true --hid_rumble_enabled=false > "runs/$NAME.stdout.txt" 2>&1
echo "exit $? after $(( $(date +%s) - START )) s"
# All parts of the log, the oldest first (the SDK starts a new file at log_max_file_size_mb, 5 MB).
rm -f "runs/$NAME.log"
find logs "$UD" -maxdepth 2 -name "*.log" -newermt "@$START" -printf '%T@ %p\n' 2>/dev/null | sort -n | cut -d' ' -f2- | while read -r l; do cat "$l"; done > "runs/$NAME.log"
grep -E "critical|FATAL|\[error\]" "runs/$NAME.log" 2>/dev/null | head -5
for i in $(seq 1 480); do pgrep -f "[p]erf_all.sh $NAME" > /dev/null || break; sleep 1; done  # perf writes its reports
