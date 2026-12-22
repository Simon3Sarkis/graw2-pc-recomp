#!/bin/bash
# From the PC (Git Bash): run a test script on the Steam Deck and fetch its log, power / thread log and snaps (after
# the Forza 3 port's script). Holds _shared/locks/deck.lock for this one run.
# Usage: tools/deck/remote_run.sh <graw2|graw2_campaign> <name> <script.txt> [--flags...]
# RUN=run_nested.sh: in a display of its own, for scripts with window input (snap do_...); SIZE=<w>x<h> of that display.
# Results: work/runs/<name>.log, .mon.txt; work/snaps/<name>/. "OVERLAP" in the output = another game or build ran on
# the Deck meanwhile: not a result. Exit 75 = gave up waiting.
set -u
cd "$(dirname "$0")/../.."
DECK="${DECK:-steamdeck}"; DEST="${DEST:-Projects/graw2-native}"
EXE="$1"; NAME="$2"; SCRIPT="$3"; shift 3
EXTRA=""; [ $# -gt 0 ] && EXTRA=$(printf ' %q' "$@")
LOCK="../_shared/locks/deck.lock"
BUSY='^(SuperOdyssey|fifastreet|forza3|topspin|knights|graw|clang|cc1plus|ld\.lld)'  # program names, not command lines (ORDER.md 2026-12-21 19:30)
got=""
for i in $(seq 1 ${WAIT_TRIES:-360}); do
  if ( set -o noclobber; echo "GRAW 2 $NAME, pid $$ $(date +%d_%H:%M), 4 min" > "$LOCK" ) 2>/dev/null; then
    names=$(ssh "$DECK" 'ps -eo comm=') && ! grep -qE "$BUSY" <<< "$names" && { got=1; break; }
    rm -f "$LOCK"
  fi
  sleep 10
done
[ -n "$got" ] || { echo "the Deck stayed busy"; exit 75; }
trap 'rm -f "$LOCK"' EXIT INT TERM
ssh "$DECK" "cd ~/$DEST && rm -rf userdata-$NAME snaps/$NAME && mkdir -p runs && \
  systemd-run --user --unit=graw2-$NAME --collect --working-directory=\$HOME/$DEST -E DISPLAY=:0 \
    -E XDG_RUNTIME_DIR=/run/user/\$(id -u) bash -c 'SIZE=${SIZE:-1280x800} bash tools/deck/${RUN:-run_native.sh} $EXE $NAME $SCRIPT$EXTRA > runs/$NAME.out 2>&1' >/dev/null && \
  for i in \$(seq 1 200); do systemctl --user is-active -q graw2-$NAME || break; \
    o=\$(ps -eo comm= | grep -E '^(SuperOdyssey|fifastreet|forza3|topspin|knights|clang|cc1plus|ld\.lld)' | head -1); \
    [ -n \"\$o\" ] && echo \"OVERLAP \$(date +%T) \$o\"; sleep 3; done; systemctl --user stop graw2-$NAME 2>/dev/null; cat runs/$NAME.out"
mkdir -p work/runs "work/snaps/$NAME"
scp -q "$DECK:$DEST/runs/$NAME.log" "$DECK:$DEST/runs/$NAME.mon.txt" work/runs/ || true
grep -q "snap do_" "$SCRIPT" && scp -q "$DECK:$DEST/runs/$NAME.post.txt" work/runs/
grep -q "phase: perf" "$SCRIPT" && scp -q "$DECK:$DEST/runs/$NAME.perf.txt" work/runs/
scp -q -r "$DECK:$DEST/snaps/$NAME/." "work/snaps/$NAME/" 2>/dev/null || true
