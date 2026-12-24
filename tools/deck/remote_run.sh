#!/bin/bash
# From the PC (Git Bash): run a test script on the Steam Deck and fetch its log, power / thread log and snaps (after
# the Forza 3 port's script). Holds _shared/locks/deck.lock for this one run.
# Usage: tools/deck/remote_run.sh <graw2|graw2_campaign> <name> <script.txt> [--flags...]
# RUN=run_nested.sh: in a display of its own, for scripts with window input (snap do_...); SIZE=<w>x<h> of that display.
# Results: work/runs/<name>.log, .mon.txt; work/snaps/<name>/. "OVERLAP" in the output = another game or build ran on
# the Deck meanwhile: not a result; "OWNER" = a game from Steam was started, ours was stopped. Exit 75 = gave up waiting.
set -u
cd "$(dirname "$0")/../.."
DECK="${DECK:-steamdeck}"; DEST="${DEST:-Projects/graw2-native}"
EXE="$1"; NAME="$2"; SCRIPT="$3"; shift 3
EXTRA=""; [ $# -gt 0 ] && EXTRA=$(printf ' %q' "$@")
LOCK="../_shared/locks/deck.lock"
# TURN=1: the lock is held for a whole turn already (its text begins with "GRAW 2 turn"); it stays afterwards.
# Program names, not command lines (ORDER.md 2026-12-21 19:30). Anything started from Steam counts too, whatever it is: that is the owner
# with the Deck in hand (Steam starts each through its program "reaper"; from Knights Contract's and Forza 3's scripts). LIMIT=<s> ends a game that hangs, RuntimeMaxSec everything, even with this PC gone.
OTHERS='SuperOdyssey|fifastreet|forza3|topspin|knights|[Tt]wisted|rpcs3|clang|cc1plus|ld\.lld'
LOOK='ps -eo comm=; pgrep -f "[S]teamLaunch AppId=" >/dev/null && echo steam-game; true'
free() { names=$(ssh -n -o ConnectTimeout=8 "$DECK" "$LOOK") && [ -n "$names" ] && ! grep -E "^($OTHERS|graw|steam-game|reaper$)" <<< "$names"; }
[ "${CHECK_ONLY:-}" = 1 ] && { free; exit; }  # 0 = nobody's game there; else its name
got=""
for i in $(seq 1 ${WAIT_TRIES:-360}); do
  if [ -n "${TURN:-}" ]; then
    grep -q "^GRAW 2 turn" "$LOCK" 2>/dev/null || { echo "the turn's lock is gone"; exit 74; }
    free && { got=1; break; }
  elif ( set -o noclobber; echo "GRAW 2 $NAME, pid $$ $(date +%d_%H:%M), 4 min" > "$LOCK" ) 2>/dev/null; then
    free && { got=1; break; }
    rm -f "$LOCK"
  fi
  sleep 10
done
[ -n "$got" ] || { echo "the Deck stayed busy"; exit 75; }
[ -n "${TURN:-}" ] || trap 'rm -f "$LOCK"' EXIT INT TERM
ssh "$DECK" "cd ~/$DEST && rm -rf userdata-$NAME snaps/$NAME && mkdir -p runs && \
  systemd-run --user --unit=graw2-$NAME --collect --property=RuntimeMaxSec=1200 --working-directory=\$HOME/$DEST -E DISPLAY=:0 \
    -E XDG_RUNTIME_DIR=/run/user/\$(id -u) -E LIMIT=${LIMIT:-420} bash -c 'SIZE=${SIZE:-1280x800} bash tools/deck/${RUN:-run_native.sh} $EXE $NAME $SCRIPT$EXTRA > runs/$NAME.out 2>&1' >/dev/null && \
  for i in \$(seq 1 390); do systemctl --user is-active -q graw2-$NAME || break; \
    o=\$(ps -eo comm= | grep -E '^($OTHERS)' | head -1); [ -n \"\$o\" ] && echo \"OVERLAP \$(date +%T) \$o\"; \
    { pgrep -x reaper || pgrep -f '[S]teamLaunch AppId='; } >/dev/null && { echo \"OWNER \$(date +%T) a game from Steam: ours stops\"; break; }; sleep 3; done; \
  systemctl --user stop graw2-$NAME 2>/dev/null; cat runs/$NAME.out"
mkdir -p work/runs "work/snaps/$NAME"
scp -q "$DECK:$DEST/runs/$NAME.log" "$DECK:$DEST/runs/$NAME.mon.txt" work/runs/ || true
grep -q "snap do_" "$SCRIPT" && scp -q "$DECK:$DEST/runs/$NAME.post.txt" work/runs/
grep -q "phase: perf" "$SCRIPT" && scp -q "$DECK:$DEST/runs/$NAME."{threads.txt,perf.txt,callers.txt,perf.log} work/runs/
scp -q -r "$DECK:$DEST/snaps/$NAME/." "work/snaps/$NAME/" 2>/dev/null || true
