#!/bin/sh
# install.sh MOD WAS: make install in a mods folder of its own takes the mod's earlier name's file out and leaves the
# others; and the mod keeps off while that file's there (someone put it back), so the two never run together
set -eu
mod=$1 was=$2 ext=${1##*.} name=$(basename "$1")
d=$(mktemp -d); trap 'rm -rf "$d"' EXIT
check() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; exit 1; fi; }
mkdir -p "$d/mods folder/live"; for f in "$was.$ext" "live/$was.$ext" "other.$ext"; do echo x >"$d/mods folder/$f"; done
make -s install MODS="$d/mods folder"
check "installed, whole" 'cmp -s "$mod" "$d/mods folder/$name"'
check "its earlier name's file gone, from live/ too" '[ ! -e "$d/mods folder/$was.$ext" ] && [ ! -e "$d/mods folder/live/$was.$ext" ]'
check "another mod left as it is" '[ "$(cat "$d/mods folder/other.$ext")" = x ]'
check "nothing half done left" '[ "$(ls -A "$d/mods folder" | grep -c "^\.")" = 0 ]'
load() { python3 -c 'import ctypes,sys; ctypes.CDLL(sys.argv[1])' "$d/mods folder/$name" 2>&1; }
check "alone: it doesn't keep off (this isn't the game, it says)" 'load | grep -q "not an RS Re-ARMed game"'
echo x >"$d/mods folder/$was.$ext"
check "the earlier one there too: it keeps off, and says so" 'load | grep -q "keeping off.*$was"'
