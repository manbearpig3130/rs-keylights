import hashlib
import struct

import pytest
from builders import psarc
from conftest import TEST_KEYS
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

from rs_keylights import keys
from rs_keylights.psarc import CFB, Archive, write_archive

KEY = bytes(range(32, 64))  # (made up: the game's are found by their digests, here these ones')
IV = bytes(range(16, 32))
PROFILE = bytes(range(64, 96))


@pytest.fixture
def made_up(monkeypatch, tmp_path):
    """keys.py as it is outside the tests, knowing made-up keys, with a keys file and a game folder of the test's."""
    known = {name: (hashlib.sha256(key).hexdigest(), len(key), name) for name, key in
             (("archive", KEY), ("archive-iv", IV), ("profile", PROFILE), ("chart-mac", bytes(32)),
              ("chart-pc", bytes(range(1, 33))))}
    monkeypatch.setattr(keys, "KNOWN", known)
    monkeypatch.setattr(keys, "KEYS_FILE", tmp_path / "keys")
    monkeypatch.setattr(keys, "REARMED", tmp_path / "rearmed")
    monkeypatch.setattr(keys, "STEAM_GAME_DIR", tmp_path / "steam")
    monkeypatch.delenv(keys.GAME_DIR_ENV, raising=False)
    keys.use(None)
    yield tmp_path
    keys.use(TEST_KEYS)


def game(folder, archive_key=KEY, iv=IV):
    """A game folder: its image holding the archives' key as hex digits and the profiles' as bytes, and an archive."""
    image = folder / keys.IMAGES[1]
    image.parent.mkdir(parents=True)
    image.write_bytes(b"\x00" * 1000 + archive_key.hex().upper().encode() + b"\x00" * 1000 + PROFILE + b"\x01" * 500)
    # (the profiles' key at 2064: a multiple of STEP)
    toc = bytes(16) + bytes(14)  # (entry 0: its digest zeros, as the game's are)
    table = Cipher(algorithms.AES(archive_key), CFB(iv)).encryptor().update(toc)
    (folder / "songs.psarc").write_bytes(struct.pack(">4sI4sIIIII", b"PSAR", 0x10004, b"zlib", 62, 30, 1, 65536, 4)
                                         + table)


def test_found_in_the_game_and_noted(made_up):
    game(made_up / "steam")
    assert keys.get("archive") == KEY
    assert keys.get("archive-iv") == IV
    assert keys.get("profile") == PROFILE
    noted = keys.read_file()
    assert noted == {"archive": KEY, "archive-iv": IV, "profile": PROFILE}
    assert (made_up / "keys").stat().st_mode & 0o777 == 0o600
    (made_up / "steam" / keys.IMAGES[1]).unlink()  # (the next time, from the keys file alone)
    keys.use(None)
    assert keys.get("profile") == PROFILE


def test_game_dirs_in_order(made_up, monkeypatch):
    (made_up / "rearmed").mkdir()
    (made_up / "rearmed" / "game-dir").write_text(str(made_up / "elsewhere") + "\n")
    monkeypatch.setenv(keys.GAME_DIR_ENV, str(made_up / "env"))
    assert keys.game_dirs() == [made_up / "env", made_up / "elsewhere", made_up / "rearmed" / "game",
                                made_up / "steam"]
    game(made_up / "elsewhere")
    assert keys.get("archive") == KEY


def test_a_wrong_key_is_not_taken(made_up):
    game(made_up / "steam", archive_key=bytes(32))  # (64 hex digits, but not the key)
    with pytest.raises(keys.MissingKey, match="archive"):
        keys.get("archive")


def test_charts_keys_from_the_keys_file_only(made_up):
    game(made_up / "steam")
    with pytest.raises(keys.MissingKey) as missing:
        keys.get("chart-mac")
    assert "chart-mac" in str(missing.value) and str(made_up / "keys") in str(missing.value)
    (made_up / "keys").write_text("# a comment\nchart-mac " + bytes(32).hex() + "  # (its note)\n"
                                  "chart-pc 00\nnothing here\narchive " + bytes(range(32)).hex() + "\n")
    keys.use(None)
    assert keys.get("chart-mac") == bytes(32)
    assert keys.read_file() == {"chart-mac": bytes(32)}  # (a key that's wrong is passed over)
    assert keys.get("archive") == KEY  # (so the game's is looked for)


def test_note_keeps_the_file(made_up):
    (made_up / "keys").write_text("chart-mac " + bytes(32).hex())
    keys.note("profile", PROFILE)
    assert keys.read_file() == {"chart-mac": bytes(32), "profile": PROFILE}


def test_archives_read_without_the_iv(tmp_path):
    """Reading needs the archives' key only: the IV only changes entry 0's digest."""
    path = tmp_path / "a.psarc"
    path.write_bytes(psarc({"x.txt": b"hello"}))
    with Archive(path) as archive:
        assert archive.names == ["x.txt"]
    write_archive(tmp_path / "b.psarc", [("y.txt", b"there")])
    assert keys.iv_of_archive(tmp_path / "b.psarc", TEST_KEYS["archive"]) is None  # (test keys: no digest known)
    header = (tmp_path / "b.psarc").read_bytes()[32:48]
    iv = Cipher(algorithms.AES(TEST_KEYS["archive"]), modes.ECB()).decryptor().update(header)
    assert iv == TEST_KEYS["archive-iv"]
