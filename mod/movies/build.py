#!/usr/bin/env python3
"""build.py [GAME_DIR]: makes riffloop's menu movies from the player's own game and puts them in GAME_DIR/rs-keylights/.

Each movie is one of the game's (gfxassets/views/<name>.gfx in its static.psarc, read with RS Re-ARMed's cache_overlay.py,
installed beside the game) with our scene in place of its own and our functions added to its first frame, compiled by
JPEXS Free Flash Decompiler (FFDec: its ffdec-cli.jar, $FFDEC_JAR, else ~/Applications/ffdec or ~/Downloads/ffdec_*;
Java 8 or later). Nothing of the game's is kept here: only our scripts (movies/<movie>/), so it's made again from the
game at each build.

    rskeys_mixer   from mixermenu.gfx: RS-Keylights' mixer, laid out as the Launchkey's mixer page

GAME_DIR: RS Re-ARMed's game folder (default: ~/Library/Application Support/RS Re-ARMed/game).
"""
import glob
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SUPPORT = os.path.expanduser("~/Library/Application Support/RS Re-ARMed")
MOVIES = {"rskeys_mixer": ("gfxassets/views/mixermenu.gfx", "rs/views/optionsmenu/controls/MixerScene.as")}


def ffdec() -> str:
    found = [os.environ.get("FFDEC_JAR", "")] + sorted(glob.glob(os.path.expanduser("~/Applications/ffdec*/ffdec-cli.jar"))) + \
        sorted(glob.glob(os.path.expanduser("~/Downloads/ffdec*/ffdec-cli.jar")))
    for jar in found:
        if jar and os.path.exists(jar):
            return jar
    sys.exit("No FFDec (ffdec-cli.jar): set FFDEC_JAR, or unzip it in ~/Applications")


def run(jar: str, *args: str) -> None:
    done = subprocess.run(["java", "-jar", jar, *args], capture_output=True, text=True)
    if done.returncode != 0 or "error" in done.stdout.lower() and "0 errors" not in done.stdout.lower():
        sys.exit(f"FFDec {args[0]} failed:\n{done.stdout[-2000:]}{done.stderr[-2000:]}")


def main() -> None:
    game = sys.argv[1] if len(sys.argv) > 1 else os.path.join(SUPPORT, "game")
    sys.path.insert(0, SUPPORT)
    import cache_overlay  # (RS Re-ARMed's: its psarc reader and the game's key)

    jar = ffdec()
    archive = cache_overlay.Psarc(os.path.join(game, "static.psarc"))
    out_dir = os.path.join(game, "rs-keylights")
    os.makedirs(out_dir, exist_ok=True)
    for movie, (source, scene) in MOVIES.items():
        with tempfile.TemporaryDirectory(prefix="riffloop-movie-") as work:
            base = os.path.join(work, "base.gfx")
            with open(base, "wb") as f:
                f.write(archive.read(source))
            run(jar, "-export", "script", os.path.join(work, "src"), base)
            scripts = os.path.join(work, "src", "scripts")
            shutil.copy(os.path.join(HERE, movie, os.path.basename(scene)), os.path.join(scripts, "__Packages", scene))
            with open(os.path.join(scripts, "frame_1", "DoAction.as"), "a") as f, \
                    open(os.path.join(HERE, movie, "bridge.as")) as bridge:
                f.write("\n" + bridge.read())
            made = os.path.join(work, movie + ".gfx")
            run(jar, "-importScript", base, made, scripts)
            shutil.copy(made, os.path.join(out_dir, movie + ".gfx"))
            print(f"{movie}: {os.path.join(out_dir, movie + '.gfx')} ({os.path.getsize(made)} bytes, from {source})")


if __name__ == "__main__":
    main()
