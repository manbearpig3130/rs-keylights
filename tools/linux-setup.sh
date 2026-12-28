#!/bin/sh
# linux-setup.sh [--drums] [--desktop] [--device auto|cuda|cpu] [REARMED_MODS] [-- GUI ARGS...]: rs-keylights on
# Linux (x86-64), with RS Re-ARMed's Linux edition and its rs-keylights mod (make -C mod install) in the game:
#
#   .venv            rs-keylights' own Python (uv sync: Python 3.12, with the drums and listen extras)
#   the decoder      a song's audio decoded as the game decodes it, for its parts (stems) and the song's own audio:
#                    rearmed-mods' Linux Song Stems helper, as RS Re-ARMed's Linux edition has it installed
#                    (~/.local/share/rs-rearmed/stems/rs-stems), else built from its source (REARMED_MODS, its
#                    port/linux-stems: default ~/git/rearmed-mods) into
#                    ~/Library/Application Support/rs-keylights/drums/rs-stems-drums ($RS_KEYLIGHTS_DRUMS_TOOLS)
#   BS-RoFormer SW   the split server's own Python, code and models (tools/rs-keylights-split-server.py
#                    --setup-only), in ~/.local/share/rs-keylights-split ($RS_KEYLIGHTS_SPLIT_DATA): PyTorch for the
#                    NVIDIA GPU if nvidia-smi finds one (about 4 GB), else for the CPU (many times slower), and the
#                    checkpoints (BS-Rofo-SW-Fixed, DrumSep, RMVPE: 1.3 GB). A split server already set up on this
#                    PC is used as it is. The page's Split into parts splits with it here, one song at a time, at the
#                    idle priority.
#   --drums          the drum transcriber too (ADTOF's PyTorch port, in the drums folder's venv: the page's Make drum
#                    part, from a song's parts)
#   --desktop        an entry in the applications menu that shows the page in a window of its own, as the Mac's
#                    Dock app does (~/.local/share/applications/io.github.rs-keylights.window.desktop: it runs
#                    tools/linux-window.py, by default with --lan; GUI ARGS replace that). The window needs GTK and
#                    WebKitGTK for the system's python3 (Arch: pacman -S python-gobject webkitgtk-6.0; Fedora: dnf
#                    install python3-gobject webkitgtk6.0; Debian and Ubuntu: apt install python3-gi
#                    gir1.2-webkit-6.0); without them the entry opens the page in the browser
#                    (tools/rs-keylights-gui.sh). Either way what the server says goes to
#                    ~/.local/state/rs-keylights/gui.log. Run it again once they're installed, or to change GUI ARGS.
#
# Needs uv (Arch: pacman -S uv), and a C compiler only to build the decoder. The song's own audio and the guitar's
# input need PortAudio (Arch: pacman -S portaudio). Run it again to update. The game's codebooks are made from RS
# Re-ARMed's image as the first song's decoded.
#
# Start rs-keylights from a terminal (uv run rs-keylights gui, in this folder) or the menu entry, never from the game
# (a sidekick): RS Re-ARMed's Linux edition gives the game, and every program it starts, no socket but a unix one, so
# the page, its port and the split server would be refused there.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
drums=0 desktop=0 device=auto mods=$HOME/git/rearmed-mods
while [ $# -gt 0 ]; do
    case $1 in
        --) shift; break ;;  # (the rest: the menu entry's GUI ARGS)
        --drums) drums=1 ;;
        --desktop) desktop=1 ;;
        --device) device=$2; shift ;;
        -*) echo "linux-setup.sh: no option $1" >&2; exit 2 ;;
        *) mods=$1 ;;
    esac
    shift
done
tools=${RS_KEYLIGHTS_DRUMS_TOOLS:-$HOME/Library/Application Support/rs-keylights/drums}
split=${RS_KEYLIGHTS_SPLIT_DATA:-$HOME/.local/share/rs-keylights-split}
# (XDG's data folder only if it's absolute, as RS Re-ARMed's Linux program takes it; RS_NATIVE_HOME as it's given)
case ${XDG_DATA_HOME:-} in /*) data=$XDG_DATA_HOME ;; *) data=$HOME/.local/share ;; esac
rearmed=${RS_NATIVE_HOME:-$data/rs-rearmed}
adtof_commit=85c192e78f716ea0b111cc8a5ee4a8f6a3a4f8a9

[ "$(uname -s)" = Linux ] || { echo "This is for Linux: on the Mac, drums-setup.sh and roformer-setup.sh" >&2; exit 1; }
[ "$(uname -m)" = x86_64 ] || echo "Note: RS Re-ARMed's Linux edition is for x86-64; this is $(uname -m)" >&2
command -v uv >/dev/null || { echo "uv is needed (Arch: sudo pacman -S uv; https://docs.astral.sh/uv/)" >&2; exit 1; }
[ -d "$rearmed/game" ] || echo "Note: RS Re-ARMed's Linux edition isn't installed ($rearmed/game): install it first" >&2

echo "rs-keylights' Python"
(cd "$root" && uv sync --inexact --python 3.12 --extra drums --extra listen)  # (--inexact: what else is
# installed in it stays, dnafx-preset for the pedal, the tests' extra)

if [ -x "$tools/rs-stems-drums" ]; then
    echo "The decoder: $tools/rs-stems-drums"
elif [ -x "$rearmed/stems/rs-stems" ]; then
    echo "The decoder: Song Stems' own, $rearmed/stems/rs-stems"
elif [ -f "$mods/stems/rs_stems.c" ] && [ -f "$mods/stems/stems_linux.c" ]; then
    command -v "${CC:-cc}" >/dev/null || { echo "A C compiler is needed to build the decoder (Arch: base-devel)" >&2; exit 1; }
    echo "Building the decoder from $mods"
    mkdir -p "$tools/build"
    RS_BUILD_DIR="$tools/build" sh "$mods/stems/build.sh"
    cp "$tools/build/stems/rs-stems" "$tools/rs-stems-drums"
    echo "built $tools/rs-stems-drums"
else
    echo "No decoder: RS Re-ARMed's Linux Song Stems isn't installed ($rearmed/stems/rs-stems), and there's no" >&2
    echo "rearmed-mods source with its Linux helper at $mods (its port/linux-stems; give its folder)" >&2
    exit 1
fi

echo "BS-RoFormer SW (the split server's setup, in $split)"
uv run --no-project --python 3.12 python "$here/rs-keylights-split-server.py" --setup-only --data "$split" \
    --device "$device"

if [ "$drums" = 1 ]; then
    echo "The drum transcriber (ADTOF), in $tools/venv"
    mkdir -p "$tools"
    uv venv --allow-existing --python 3.12 "$tools/venv"
    if ! command -v nvidia-smi >/dev/null || ! nvidia-smi -L >/dev/null 2>&1; then
        uv pip install --python "$tools/venv/bin/python" torch --index-url https://download.pytorch.org/whl/cpu
    fi
    uv pip install --python "$tools/venv/bin/python" "git+https://github.com/xavriley/ADTOF-pytorch@$adtof_commit"
fi

if [ "$desktop" = 1 ]; then
    apps=$data/applications
    id=io.github.rs-keylights.window  # (linux-window.py's application id: the window's, for the desktop to match)
    # An argument as a menu entry's Exec has it: in double quotes, with \ " ` $ escaped (twice), and % doubled
    quoted() { printf '"%s"' "$(printf '%s' "$1" | sed -e 's/[\\"`$]/\\\\&/g' -e 's/%/%%/g')"; }
    args=
    for arg in "$@"; do args="$args $(quoted "$arg")"; done
    python=/usr/bin/python3  # (the system's, whose GTK bindings the distribution installs; not a venv's)
    [ -x "$python" ] || python=$(command -v python3 || echo python3)
    mkdir -p "$apps"
    cp "$here/rs-keylights-icon.png" "$apps/rs-keylights.png"
    rm -f "$apps/rs-keylights.desktop"  # (the entry before the window, by its earlier name)
    if toolkit=$("$python" "$here/linux-window.py" --check 2>/dev/null); then
        run="$(quoted "$python") $(quoted "$here/linux-window.py")$args"
        shown="in a window of its own ($toolkit)"
    else
        run="$(quoted "$here/rs-keylights-gui.sh")$args"
        shown="in the browser"
        echo "Note: the menu entry opens the page in the browser. rs-keylights' own window needs GTK and WebKitGTK" >&2
        echo "for the system's python3. Arch: sudo pacman -S python-gobject webkitgtk-6.0; Fedora: sudo dnf install" >&2
        echo "python3-gobject webkitgtk6.0; Debian and Ubuntu: sudo apt install python3-gi gir1.2-webkit-6.0 (or" >&2
        echo "gir1.2-webkit2-4.1 where there's no 6.0). Then run linux-setup.sh --desktop again." >&2
    fi
    cat >"$apps/$id.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=rs-keylights
Comment=Rocksmith's notes on the keyboard and the Launchkey, and the song's parts in the game
Exec=env UV=$(quoted "$(command -v uv)") $run
Icon=$apps/rs-keylights.png
Terminal=false
Categories=AudioVideo;Audio;Music;
StartupWMClass=$id
SingleMainWindow=true
EOF
    echo "In the applications menu: rs-keylights, $shown ($apps/$id.desktop)"
fi

command -v ldconfig >/dev/null && ! ldconfig -p 2>/dev/null | grep -q libportaudio.so.2 &&
    echo "Note: no PortAudio here: the song's own audio and the guitar's input need it (Arch: sudo pacman -S portaudio)" >&2
echo "ready: uv run rs-keylights gui, in $root (or the menu entry: --desktop), never from the game"
