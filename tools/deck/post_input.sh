#!/bin/bash
# Window input for a test run on the Deck, the counterpart of tools/post_input.ps1: watches snaps/<name> for snaps called
# do_<n>_<action>[_<arg>...] and sends that action to the game's window with xdotool (part of SteamOS).
#   key_<Name>  move_<x>_<y>  click_<x>_<y>  rclick_<x>_<y> (in 1/1000 of the window)  wheel_<n>  close  size_<w>_<h>
#   file              a copy of the settings file as it is now: runs/<name>.<snap>.toml
# Only for a display the game has to itself: with DISPLAY=:0 the input could reach Steam, so that one is refused.
# Started by run_native.sh; ends with the game. Usage: tools/deck/post_input.sh <name>
cd "$(dirname "$0")/../.." || exit 1
DIR="snaps/$1"
[ "$DISPLAY" = ":0" ] && { echo "DISPLAY=:0 is Steam's: no window input"; exit 1; }
WIN=""
for i in $(seq 1 120); do
  PID=$(pgrep -x graw2_campaign | head -1)
  [ -n "$PID" ] && WIN=$(xdotool search --onlyvisible --pid "$PID" 2>/dev/null | tail -1)
  [ -n "$WIN" ] && break
  sleep 0.5
done
[ -n "$WIN" ] || { echo "no window"; exit 1; }
echo "window $WIN of $PID: $(xdotool getwindowname "$WIN") $(xdotool getwindowgeometry --shell "$WIN" | grep -E 'WIDTH|HEIGHT' | tr '\n' ' ')"
xdotool windowfocus "$WIN"
declare -A DONE
at() { eval "$(xdotool getwindowgeometry --shell "$WIN" | grep -E '^(WIDTH|HEIGHT)=')"; xdotool mousemove --window "$WIN" $((WIDTH * $1 / 1000)) $((HEIGHT * $2 / 1000)); }
while kill -0 "$PID" 2>/dev/null; do
  for f in "$DIR"/do_*; do
    [ -e "$f" ] || continue
    n=$(basename "${f%.*}"); [ -n "${DONE[$n]:-}" ] && continue
    DONE[$n]=1
    IFS=_ read -r _ _ what a b <<< "$n"
    xdotool windowfocus "$WIN"
    case "$what" in
      key) k=$a; case "$a" in PageUp) k=Prior;; PageDown) k=Next;; Backspace) k=BackSpace;; Space) k=space;; ?) k=${a,,};; esac
           xdotool keydown "$k"; sleep 0.09; xdotool keyup "$k";;
      move) at "$a" "$b";;
      click|rclick) c=1; [ "$what" = rclick ] && c=3; at "$a" "$b"; sleep 0.03; xdotool mousedown $c; sleep 0.06; xdotool mouseup $c;;
      wheel) c=4; [ "$a" -lt 0 ] && c=5; xdotool click --repeat "${a#-}" $c;;
      close) xdotool windowquit "$WIN";;
      file) sleep 0.3; cp graw2.user.toml "runs/$1.$n.toml" 2>/dev/null || echo "no settings file";;
      size) xdotool windowsize "$WIN" "$a" "$b";;
    esac
    echo "$(date +%T.%3N) $n"
  done
  sleep 0.015
done
