#!/bin/bash
# run_native.sh inside a gamescope of its own (headless: nothing on the Deck's screen), so the game has a display to
# itself and the input focus. For scripts with window input (post_input.sh): on the Deck's own displays the focus stays
# with Steam, and the game gets no key or click. Not for measuring: this is one more compositor on the GPU.
#   SIZE=1280x800   the size of that display
cd "$(dirname "$0")/../.." || exit 1
S="${SIZE:-1280x800}"; W=${S%x*}; H=${S#*x}
exec gamescope --backend headless -W "$W" -H "$H" -w "$W" -h "$H" -r 60 -- tools/deck/run_native.sh "$@"
