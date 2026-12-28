"""The keys of the game's encrypted files, from the player's own copy of the game: none of them is in this repository.

Rocksmith 2014 encrypts its archives' tables of contents (.psarc), its charts (.sng) and its profiles with AES.
rs-keylights knows each key only by its SHA-256 (KNOWN) and gets the key itself, the first time it's needed, from:

  1. The keys file (KEYS_FILE: ~/Library/Application Support/rs-keylights/keys), a key a line: its name and its hex
     digits ("chart-mac 0123..."); "#" starts a comment.
  2. The game, for the keys it holds as they are: the archives' key and the profiles' key, in the Mac game's image
     (as Steam has it, or RS Re-ARMed's copy), and the archives' IV, worked out from one of the game's archives (the
     first block of an encrypted table is the IV encrypted with the key: entry 0's digest is sixteen zero bytes).
     What's found is noted in the keys file, so it's looked for once.

The charts' keys (the Mac's and the PC's) aren't in the game's files as they are, so they go in the keys file by hand
(the README's "Keys"); on Linux they're found in rearmed-mods' library too, when that's installed in the game's mods. A key that can't be found raises MissingKey, which says where it was looked for.
"""

from __future__ import annotations

import hashlib
import mmap
import os
import re
from pathlib import Path

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

from . import homes

SUPPORT = Path.home() / "Library" / "Application Support"
KEYS_FILE = SUPPORT / "rs-keylights" / "keys"  # (on Linux too: a plain folder there)
GAME_DIR_ENV = "RS_KEYLIGHTS_GAME_DIR"
REARMED = homes.rearmed_home()  # (on Linux, ~/.local/share/rs-rearmed: homes.py)
STEAM_GAME_DIR = SUPPORT / "Steam" / "steamapps" / "common" / "Rocksmith2014"
IMAGES = (Path("Rocksmith2014.app") / "Contents" / "Resources" / "Rocksmith2014.x86_64",  # (RS Re-ARMed's copy)
          Path("Rocksmith2014.app") / "Contents" / "MacOS" / "Rocksmith2014",  # (the game as Steam has it)
          *((Path("..") / "image" / "Rocksmith2014_x64_decrypted",) if homes.LINUX else ()))  # (RS Re-ARMed's Linux
# edition's, beside its game folder)

# name: (SHA-256 of the key's bytes, its length, what it's for)
KNOWN = {
    "archive": ("797ed732235e757fe779ae0517d042803d06ac56a10c7ef55672507d7e67c1ca", 32, "the song archives' contents"),
    "archive-iv": ("e0301bf15e15c05e16307e7c2d5c23fa78d2db3ab2daf47b3c11114bd3ea4b27", 16,
                   "writing song archives the game reads"),
    "profile": ("e33e2f512171b24f61e249f9fad4412321989594cba23e6784d7679e7bcfad15", 32, "the player's profile"),
    "chart-mac": ("71a008be85dda34fb29a59b5f0900212e10810547716995b82fc52c56fd17f5f", 32, "the Mac's charts (.sng)"),
    "chart-pc": ("3ccc3de4e1d18edae8cca041b0f4ef44ef72e8da2295ef3ada9d1ecb202d239b", 32, "the PC's charts (.sng)"),
}
IN_IMAGE = {"archive": "hex", "profile": "raw"}  # how the game's image holds them: as 64 hex digits, or as bytes
IN_MODS = ("chart-mac", "chart-pc")  # (on Linux: as rearmed-mods' library, installed in the game's mods, holds them)
STEP = 8  # (where a key held as bytes may start in the image: every 8th byte)

_HEX64 = re.compile(rb"(?<![0-9A-Fa-f])[0-9A-Fa-f]{64}(?![0-9A-Fa-f])")
_found: dict[str, bytes] = {}
_own: dict[str, bytes] | None = None  # a caller's own keys (tests), checked against nothing


class MissingKey(ValueError):
    pass


def use(own: dict[str, bytes] | None) -> None:
    """Keys of the caller's own in place of the game's (tests, with files made with them); None ends it."""
    global _own
    _own = dict(own) if own is not None else None
    _found.clear()


def get(name: str) -> bytes:
    """The key NAME (one of KNOWN's), as bytes."""
    if _own is not None:
        if name not in _own:
            raise MissingKey(f"no test key {name}")
        return _own[name]
    if name not in _found:
        _found[name] = _look_for(name)
    return _found[name]


def is_key(name: str, key: bytes) -> bool:
    digest, length, _what = KNOWN[name]
    return len(key) == length and hashlib.sha256(key).hexdigest() == digest


def read_file(path: Path | None = None) -> dict[str, bytes]:
    """The keys file's keys (those that are right; any other line is passed over)."""
    path = path or KEYS_FILE
    try:
        text = path.read_text()
    except OSError:
        return {}
    keys = {}
    for line in text.splitlines():
        words = line.split("#", 1)[0].split()
        if len(words) == 2 and words[0] in KNOWN:
            try:
                key = bytes.fromhex(words[1])
            except ValueError:
                continue
            if is_key(words[0], key):
                keys[words[0]] = key
    return keys


def note(name: str, key: bytes, path: Path | None = None) -> None:
    """Add a key to the keys file (the player's own, outside the repository)."""
    path = path or KEYS_FILE
    try:
        path.parent.mkdir(parents=True, exist_ok=True)
        old = path.read_text() if path.exists() else ("# Rocksmith's keys, from this Mac's copy of the game (rs-keylights' "
                                                      "keys.py). Keep this file out of any repository.\n")
        path.write_text(old + ("" if old.endswith("\n") or not old else "\n") + f"{name} {key.hex().upper()}\n")
        path.chmod(0o600)
    except OSError:
        pass  # (found again next time)


def game_dirs() -> list[Path]:
    """The game folders to look in: RS_KEYLIGHTS_GAME_DIR's, RS Re-ARMed's copy, Steam's (the Mac's)."""
    dirs = []
    if os.environ.get(GAME_DIR_ENV):
        dirs.append(Path(os.environ[GAME_DIR_ENV]).expanduser())
    try:
        dirs.append(Path((REARMED / "game-dir").read_text().strip()))
    except OSError:
        pass
    dirs += [REARMED / "game", STEAM_GAME_DIR]
    return list(dict.fromkeys(dirs))


def in_image(name: str, image: Path) -> bytes | None:
    """Key NAME as the game's image (an executable) holds it, or None."""
    try:
        with open(image, "rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
            if IN_IMAGE.get(name) == "hex":
                for found in _HEX64.finditer(m):
                    key = bytes.fromhex(found.group().decode())
                    if is_key(name, key):
                        return key
                return None
            length = KNOWN[name][1]
            digest = KNOWN[name][0]
            sha256 = hashlib.sha256
            for at in range(0, len(m) - length + 1, STEP):
                if sha256(m[at:at + length]).hexdigest() == digest:
                    return m[at:at + length]
    except (OSError, ValueError):  # unreadable, or empty
        pass
    return None


def iv_of_archive(archive: Path, key: bytes) -> bytes | None:
    """The archives' IV as an archive of the game shows it (its table's first block, decrypted), or None."""
    try:
        with open(archive, "rb") as f:
            header = f.read(48)
    except OSError:
        return None
    if len(header) < 48 or header[:4] != b"PSAR" or not int.from_bytes(header[28:32], "big") & 4:
        return None
    decryptor = Cipher(algorithms.AES(key), modes.ECB()).decryptor()
    iv = decryptor.update(header[32:48]) + decryptor.finalize()
    return iv if is_key("archive-iv", iv) else None


def _look_for(name: str) -> bytes:
    noted = read_file()
    if name in noted:
        return noted[name]
    found = None
    dirs = game_dirs()
    if name in IN_IMAGE:
        found = next((key for d in dirs for image in IMAGES if (key := in_image(name, d / image))), None)
    elif name in IN_MODS and homes.LINUX:
        found = in_image(name, REARMED / "mods" / "rearmed-mods.so")
    elif name == "archive-iv":
        archives = [d / "songs.psarc" for d in dirs] + [p for d in dirs for p in sorted(d.glob("dlc/*.psarc"))[:3]]
        found = next((iv for a in archives if a.is_file() and (iv := iv_of_archive(a, get("archive")))), None)
    if found is None:
        what = KNOWN[name][2]
        where = (f"in the game ({', '.join(str(d) for d in dirs)}) or " if name in IN_IMAGE or name == "archive-iv"
                 else "")
        raise MissingKey(f"Rocksmith's key for {what} ({name}) wasn't found {where}in {KEYS_FILE}. "
                         f"Add it there as a line \"{name} <its hex digits>\" (see the README's Keys).")
    note(name, found)
    return found
