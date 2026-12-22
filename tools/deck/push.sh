#!/bin/bash
# From the PC (Git Bash): copy the native Linux package (WSL: /root/graw2/dist/graw2-deck-linux) to the Steam Deck, and
# with --with-game the extracted game too (6.8 GB, a test copy, needed once; files already there with the same size
# are skipped, so it can be run again after a stop).
# Every piece (up to 3 GB, about 30 s) is copied under _shared/locks/deck.lock, which is free between pieces.
set -u
cd "$(dirname "$0")/../.."
DECK="${DECK:-steamdeck}"; DEST="${DEST:-Projects/graw2-native}"
LOCK="../_shared/locks/deck.lock"
BUSY='^(SuperOdyssey|fifastreet|forza3|topspin|knights|graw)'  # program names, not command lines (ORDER.md)
got=0
take() {
  for i in $(seq 1 "${WAIT_TRIES:-720}"); do
    if ( set -o noclobber; echo "GRAW 2 copying files, pid $$ $(date +%d_%H:%M), 2 min" > "$LOCK" ) 2>/dev/null; then
      got=1
      names=$(ssh -o ConnectTimeout=8 "$DECK" 'ps -eo comm=') && ! grep -qE "$BUSY" <<< "$names" && return 0
      give
    fi
    sleep 5
  done
  echo "the Deck stayed busy"; exit 75
}
give() { [ $got = 1 ] && rm -f "$LOCK"; got=0; }
trap give EXIT INT TERM
take
echo "$(date +%T) package"
MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu-24.04 -u root --exec tar -C /root/graw2/dist/graw2-deck-linux -cf - . |
  ssh "$DECK" "mkdir -p ~/$DEST/game && tar -C ~/$DEST -xf - && chmod +x ~/$DEST/tools/deck/*.sh" || { echo "package failed"; exit 1; }
ssh "$DECK" "cd ~/$DEST/game && find . -type f -printf '%s %p\n'" | sort > work/deck_have.txt
give
[ "${1:-}" = --with-game ] || exit 0
( cd game && find . -type f ! -path './$SystemUpdate/*' -printf '%s %p\n' ) | sort > work/deck_want.txt
comm -23 work/deck_want.txt work/deck_have.txt > work/deck_todo.txt
rm -f work/deck_piece_*
awk '{s=$1; sub(/^[0-9]+ /,""); if (t && t+s>3e9) {n++; t=0} t+=s; printf "%s\n",$0 > sprintf("work/deck_piece_%03d", n)}' work/deck_todo.txt
for p in work/deck_piece_*; do
  [ -e "$p" ] || break
  take
  T0=$(date +%s)
  tar -C game --no-recursion -cf - -T "$p" | ssh "$DECK" "tar -C ~/$DEST/game -xf -" || { echo "$p failed"; exit 1; }
  give; echo "$(date +%T) $p in $(( $(date +%s) - T0 )) s"
  sleep 6
done
rm -f work/deck_piece_*
ssh "$DECK" "cd ~/$DEST/game && find . -type f -printf '%s %p\n'" | sort | comm -23 work/deck_want.txt - | head -5 | sed 's/^/missing: /'
echo "$(date +%T) done"
