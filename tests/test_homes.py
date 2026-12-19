import argparse
from pathlib import Path

import pytest

from rs_keylights import cli, homes, keys


def test_rs_rearmeds_home_on_the_mac_and_on_linux(monkeypatch, tmp_path):
    monkeypatch.delenv("RS_NATIVE_HOME", raising=False)
    monkeypatch.delenv("XDG_DATA_HOME", raising=False)
    monkeypatch.setattr(homes, "LINUX", False)
    assert homes.rearmed_home() == Path.home() / "Library" / "Application Support" / "RS Re-ARMed"
    assert homes.game_image(tmp_path) == [tmp_path / "Rocksmith2014.app" / "Contents" / "Resources" /
                                          "Rocksmith2014.x86_64"]
    monkeypatch.setattr(homes, "LINUX", True)
    assert homes.rearmed_home() == Path.home() / ".local" / "share" / "rs-rearmed"
    monkeypatch.setenv("XDG_DATA_HOME", str(tmp_path / "data"))
    assert homes.rearmed_game_dir() == tmp_path / "data" / "rs-rearmed" / "game"
    for data in ("relative", "~/data"):  # (not absolute: the Linux program's ~/.local/share, so this one's too)
        monkeypatch.setenv("XDG_DATA_HOME", data)
        assert homes.rearmed_home() == Path.home() / ".local" / "share" / "rs-rearmed"
    monkeypatch.setenv("RS_NATIVE_HOME", "~/home")  # (as it's given: the program expands no ~)
    assert homes.rearmed_home() == Path("~/home")
    monkeypatch.setenv("XDG_DATA_HOME", str(tmp_path / "data"))
    monkeypatch.setenv("RS_NATIVE_HOME", str(tmp_path / "home"))  # (the game's own: wins)
    assert homes.rearmed_home() == tmp_path / "home"
    assert homes.game_image(tmp_path / "home" / "game")[1] == tmp_path / "home" / "image" / "Rocksmith2014_x64_decrypted"


def test_on_linux_the_songs_are_rs_rearmeds_copys_of_the_game(monkeypatch, tmp_path):
    monkeypatch.setattr(homes, "LINUX", True)
    monkeypatch.setenv("RS_NATIVE_HOME", str(tmp_path / "home"))
    monkeypatch.delenv(cli.GAME_DIR_ENV, raising=False)
    monkeypatch.setattr(cli, "REARMED_GAME_DIR", tmp_path / "no-game-dir")  # (the Mac's file: none on Linux)
    (tmp_path / "home" / "game").mkdir(parents=True)
    (tmp_path / "home" / "game" / "songs.psarc").write_bytes(b"")
    assert cli.game_dir(argparse.Namespace(game_dir=None)) == tmp_path / "home" / "game"
    monkeypatch.setenv(cli.GAME_DIR_ENV, str(tmp_path / "home" / "game"))  # (the variable, as before)
    assert cli.game_dir(argparse.Namespace(game_dir=None)) == tmp_path / "home" / "game"
    monkeypatch.setattr(homes, "LINUX", False)
    monkeypatch.delenv(cli.GAME_DIR_ENV)
    monkeypatch.setattr(cli, "STEAM_GAME_DIR", tmp_path / "steam")
    with pytest.raises(ValueError, match="No Rocksmith songs"):  # (the Mac's: Steam's, as ever)
        cli.game_dir(argparse.Namespace(game_dir=None))


@pytest.mark.skipif(not homes.LINUX, reason="RS Re-ARMed's Linux edition's folders")
def test_on_linux_the_keys_come_from_the_image_beside_the_game_folder(tmp_path):
    image = tmp_path / "home" / "game" / keys.IMAGES[-1]
    assert image.resolve() == tmp_path / "home" / "image" / "Rocksmith2014_x64_decrypted"
    from rs_keylights import favorites
    assert favorites.GAME == "rs-rearmed" and favorites.PROFILES == homes.rearmed_home() / "steam"
