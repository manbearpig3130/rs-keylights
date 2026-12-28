import socket
import tempfile
from pathlib import Path
from threading import Thread

import pytest

from rs_keylights import homes
from rs_keylights.riffloop import GameLoop, RiffLoop, parse


@pytest.fixture
def listen():
    """The mod's socket, as the game has it (on Linux a unix one: RS Re-ARMed's Linux edition allows the game no
    other; on the Mac UDP on 127.0.0.1), and a RiffLoop that asks it."""
    made = []

    def mod():
        if homes.LINUX:
            folder = tempfile.mkdtemp(prefix="rl-")  # (short: a unix socket's path is 107 bytes at most)
            sock = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
            sock.bind(f"{folder}/riffloop.sock")
            made.append((sock, Path(folder)))
            return sock, RiffLoop(path=Path(folder) / "riffloop.sock")
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.bind(("127.0.0.1", 0))
        made.append((sock, None))
        return sock, RiffLoop(sock.getsockname()[1])

    yield mod
    for sock, folder in made:
        sock.close()
        if folder is not None:
            (folder / "riffloop.sock").unlink(missing_ok=True)
            folder.rmdir()


def test_the_mods_answers_are_read():
    assert parse("riffloop hook=1 riff=1 loop=12.500,20.250 calls=3") == GameLoop(True, True, (12.5, 20.25))
    assert parse("riffloop hook=0 riff=0 loop=- calls=0") == GameLoop(False, False, None)
    assert parse("riffloop error: not a command: dance") is None and parse("") is None


def test_commands_go_to_the_mod_and_its_state_comes_back(listen):
    mod, game = listen()  # (the mod, as the game has it)
    heard = []

    def answer():
        for _ in range(3):
            data, sender = mod.recvfrom(256)
            heard.append(data.decode())
            mod.sendto(b"riffloop hook=1 riff=1 loop=33.250,37.500 calls=1", sender)

    Thread(target=answer, daemon=True).start()
    assert game.loop(33.25, 37.5) == GameLoop(True, True, (33.25, 37.5))
    game.off()
    game.riff()
    assert heard == ["loop 33.250 37.500", "off", "riff"]


def test_the_tone_mixers_rows_go_to_the_mod_and_its_moves_come_back(listen):
    mod, game = listen()
    heard = []

    def answer():
        data, sender = mod.recvfrom(1024)
        heard.append(data.decode())
        mod.sendto(b"riffloop hook=1 riff=0 loop=-", sender)
        data, sender = mod.recvfrom(1024)
        heard.append(data.decode())
        mod.sendto(b"kmixed a0=55.5 keys=70.0 bad a1=mute", sender)

    Thread(target=answer, daemon=True).start()
    game.kmix([("a0", 63.0, True, "LEAD; one, two"), ("keys", 80.0, False, "LAUNCHKEY KEYS")])
    assert game.kmixed() == {"a0": 55.5, "keys": 70.0, "a1": "mute"}  # (a slider moved; Return on a row: its mute)
    assert heard == ["kmix a0,63.0,1,LEAD one two;keys,80.0,0,LAUNCHKEY KEYS", "kmixed"]  # (its labels: no , or ;)


def test_the_new_mixers_rows_have_lit_keys_and_kinds_and_its_bottom_pads_come_back(listen):
    mod, game = listen()
    heard = []

    def answer():
        data, sender = mod.recvfrom(1024)
        heard.append(data.decode())
        mod.sendto(b"riffloop hook=1 riff=0 loop=-", sender)
        data, sender = mod.recvfrom(1024)
        heard.append(data.decode())
        mod.sendto(b"kmixed a0=lights all=mute music=40.0 page=stems page=parts page=other a1=follow field=2", sender)

    Thread(target=answer, daemon=True).start()
    game.kmix([("a0", 63.0, False, "LEAD", 2, "lead", 0), ("all", 63.0, True, "ALL", -1, "all", 7)])
    assert game.kmixed() == {"a0": "lights", "all": "mute", "music": 40.0, "page": "parts", "a1": "follow",
                             "field": 2.0}  # (its page: the last)
    assert heard == ["kmix a0,63.0,0,LEAD,2,lead,0;all,63.0,1,ALL,-1,all,7", "kmixed"]


def test_the_tones_rows_go_to_the_mod_and_its_steps_come_back_added_up(listen):
    mod, game = listen()
    heard = []

    def answer():
        data, sender = mod.recvfrom(1024)
        heard.append(data.decode())
        mod.sendto(b"riffloop hook=1 riff=0 loop=-", sender)
        data, sender = mod.recvfrom(1024)
        heard.append(data.decode())
        mod.sendto(b"kmixed a0=tone:1 keys=tone:-1 a0=tone:1 a1=tone:x", sender)

    Thread(target=answer, daemon=True).start()
    game.ktones([("a0", "LEAD", "079 Overdriven Guitar"), ("keys", "LAUNCHKEY KEYS", "001 Piano, bright;")])
    assert game.kmixed() == {"a0": "tone:2", "keys": "tone:-1"}  # (Left/Right on a row: pressed twice, two steps)
    assert heard == ["ktones a0,LEAD,079 Overdriven Guitar;keys,LAUNCHKEY KEYS,001 Piano bright", "kmixed"]


def test_no_game_no_answer(listen, tmp_path):
    mod, game = listen()
    mod.close()  # (nothing listens there now: on Linux, its socket's file left behind)
    assert RiffLoop(game.port, wait=0.2, path=game.path).status() is None
    assert RiffLoop(wait=0.2, path=tmp_path / "none.sock").status() is None  # (Linux: no socket's file at all)
    assert game.time() is None


@pytest.mark.skipif(not homes.LINUX, reason="RS Re-ARMed's Linux edition's unix socket")
def test_on_linux_the_mod_is_asked_on_a_unix_socket_in_rs_rearmeds_home(monkeypatch, tmp_path):
    monkeypatch.delenv("RS_RIFFLOOP_SOCKET", raising=False)
    monkeypatch.delenv("RS_NATIVE_HOME", raising=False)
    monkeypatch.setenv("XDG_DATA_HOME", str(tmp_path / "data"))
    assert homes.riffloop_socket() == tmp_path / "data" / "rs-rearmed" / "riffloop.sock"
    monkeypatch.setenv("RS_NATIVE_HOME", str(tmp_path / "home"))  # (as the game has it: the program sets it)
    assert homes.riffloop_socket() == tmp_path / "home" / "riffloop.sock"
    folder = Path(tempfile.mkdtemp(prefix="rl-"))
    monkeypatch.setenv("RS_RIFFLOOP_SOCKET", str(folder / "riffloop.sock"))
    assert homes.riffloop_socket() == folder / "riffloop.sock"
    mod = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
    mod.bind(str(folder / "riffloop.sock"))

    def answer():
        data, sender = mod.recvfrom(256)
        assert sender and sender.startswith(b"\0")  # (autobound: an abstract name of its own, for the answer)
        mod.sendto(b"time t=2.5 screen=LearnASong_Game arr=-", sender)

    Thread(target=answer, daemon=True).start()
    assert RiffLoop().time() == (2.5, "LearnASong_Game", None)  # (no path: the default)
    mod.close()
    (folder / "riffloop.sock").unlink()
    folder.rmdir()


def test_where_the_game_is_comes_with_its_state():
    said = parse("riffloop hook=1 riff=0 loop=- calls=0 ctl=1 t=69.321 lo=72 hi=88 held=0 speed=6 4dc=69.321")
    assert said is not None and said.time == 69.321
    assert parse("riffloop hook=1 riff=0 loop=- calls=0 ctl=0 held=0 speed=0").time is None  # (not seen yet)


def test_the_games_time_asked_for_alone(listen):
    mod, game = listen()
    answers = [b"time t=13.2040 screen=LearnASong_Game arr=amonpurs_lead", b"time t=- screen=MainMenu arr=-",
               b"time t=1.5 screen=LearnASong_Game",  # (a mod that doesn't say the arrangement)
               b"riffloop error: not a command: time"]  # (a mod without it)

    def answer():
        for said in answers:
            data, sender = mod.recvfrom(256)
            assert data == b"time"
            mod.sendto(said, sender)

    Thread(target=answer, daemon=True).start()
    assert game.time() == (13.204, "LearnASong_Game", "amonpurs_lead")
    assert game.time() == (None, "MainMenu", None)  # (no song's playback seen)
    assert game.time() == (1.5, "LearnASong_Game", "")
    assert game.time() is None


def test_the_songs_parts_go_to_the_mod_and_its_state_says_whose_are_mapped(listen):
    assert parse("riffloop hook=1 riff=0 loop=- parts=4242:17").parts == (4242, 17)
    assert parse("riffloop hook=1 riff=0 loop=-").parts is None  # (an older mod)
    mod, game = listen()
    heard = []

    def answer():
        for _ in range(3):
            data, sender = mod.recvfrom(1024)
            heard.append(data.decode())
            mod.sendto(b"riffloop hook=1 riff=0 loop=- parts=4242:0", sender)

    Thread(target=answer, daemon=True).start()
    assert game.kparts("/tmp/song parts.pcm").parts == (4242, 0)
    game.kgains([1.0, -0.5, 0.25])
    game.kparts(None)
    assert heard == ["kparts /tmp/song parts.pcm", "kgains 1.0000 -0.5000 0.2500", "kparts off"]


def test_the_games_guitar_and_bass_volumes_are_read():
    from rs_keylights.riffloop import parse
    assert parse("riffloop hook=1 riff=0 loop=- music=80 guitar=0,62.5 parts=0:0").guitar == (0.0, 62.5)
    assert parse("riffloop hook=1 riff=0 loop=- music=80 guitar=-,- parts=0:0").guitar is None
    assert parse("riffloop hook=1 riff=0 loop=- music=80").guitar is None  # (an older mod)
