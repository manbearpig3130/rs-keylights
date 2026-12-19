#!/bin/sh
# rs-keylights-gui.sh [OPTIONS]: the page (rs-keylights gui), from this checkout, in the browser, as linux-setup.sh's
# menu entry starts it where GTK and WebKitGTK aren't there for its own window (linux-window.py). Not from a terminal,
# what it says goes to ${XDG_STATE_HOME:-~/.local/state}/rs-keylights/gui.log. Never from the game: RS Re-ARMed's Linux
# edition gives the game, and every program it starts, no socket but a unix one.
set -eu
cd "$(dirname "$0")/.."
if [ ! -t 1 ]; then
    log=${XDG_STATE_HOME:-$HOME/.local/state}/rs-keylights
    mkdir -p "$log"
    exec >>"$log/gui.log" 2>&1
    echo "--- $(date)"
fi
exec "${UV:-uv}" run rs-keylights gui "$@"
