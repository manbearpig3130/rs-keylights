"""Where RS Re-ARMed keeps its files, on the Mac and on Linux, and where its rs-keylights mod listens.

On the Mac, RS Re-ARMed's home is ~/Library/Application Support/RS Re-ARMed, and riffloop listens on UDP
127.0.0.1:RS_RIFFLOOP_PORT (9939). Its Linux edition keeps the same folders in ~/.local/share/rs-rearmed
($XDG_DATA_HOME/rs-rearmed; RS_NATIVE_HOME, which the game is always given, wins), and refuses the game any socket
but a unix one (its network guard: loopback too), so riffloop listens on a unix datagram socket there instead:
RS_RIFFLOOP_SOCKET, else riffloop.sock in that home. rs-keylights' own folders are as on the Mac on either
(~/Library/..., a plain folder on Linux).
"""

from __future__ import annotations

import os
import sys
from pathlib import Path

LINUX = sys.platform.startswith("linux")
SOCKET_ENV = "RS_RIFFLOOP_SOCKET"


def rearmed_home() -> Path:
    """RS Re-ARMed's home: its game, mods, saves (steam/), logs and Song Stems' helper."""
    if not LINUX:
        return Path.home() / "Library" / "Application Support" / "RS Re-ARMed"
    # (as the Linux program works it out, linux/src/main.c: RS_NATIVE_HOME as it's given, XDG_DATA_HOME only if
    # it's absolute, as XDG says, else ~/.local/share; no ~ expanded in either, so the game's home is this one)
    if os.environ.get("RS_NATIVE_HOME"):
        return Path(os.environ["RS_NATIVE_HOME"])
    data = os.environ.get("XDG_DATA_HOME")
    return (Path(data) if data and data.startswith("/") else Path.home() / ".local" / "share") / "rs-rearmed"


def rearmed_game_dir() -> Path:
    """RS Re-ARMed's copy of the game (its home's game/)."""
    return rearmed_home() / "game"


def game_image(game_dir: Path) -> list[Path]:
    """Where the Mac game's x86-64 image may be, for a game folder: RS Re-ARMed's decrypted copy on the Mac (in the
    app), and on Linux the one beside the game folder (the home's image/, which the Linux edition runs)."""
    found = [game_dir / "Rocksmith2014.app" / "Contents" / "Resources" / "Rocksmith2014.x86_64"]
    if LINUX:
        found.append(game_dir.parent / "image" / "Rocksmith2014_x64_decrypted")
    return found


def riffloop_socket() -> Path:
    """Where riffloop listens on Linux: RS_RIFFLOOP_SOCKET, else riffloop.sock in RS Re-ARMed's home."""
    if os.environ.get(SOCKET_ENV):
        return Path(os.environ[SOCKET_ENV])  # (as riffloop takes it: no ~ expanded)
    return rearmed_home() / "riffloop.sock"
