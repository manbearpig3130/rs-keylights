import os
import subprocess
import sys
import time

import pytest

from rs_keylights import pedalprograms
from rs_keylights.pedalprograms import LISTENER, TONES, PedalPrograms, running_elsewhere
from test_gui import call, server  # noqa: F401 (the fixture)

HOME = "/Users/me/git"
SONG_TONES = f"{HOME}/rs-keylights/.venv/bin/python {HOME}/rs-keylights/.venv/bin/rs-keylights song-tones"
LISTEN = f"{HOME}/dnafx-preset/.venv/bin/python {HOME}/dnafx-preset/.venv/bin/dnafx-preset listen --midi-source"
STAND_IN = "import time; print('up', flush=True); time.sleep(60)"


def until(check, seconds=8.0):
    end = time.monotonic() + seconds
    while time.monotonic() < end:
        if check():
            return True
        time.sleep(0.05)
    return False


def test_what_sidekicks_started_is_known():
    rows = [(1, 0, "/sbin/launchd"), (10, 1, "/Applications/RS Re-ARMed.app/Contents/MacOS/Rocksmith2014"),
            (20, 10, f"/bin/sh -c set -m eval sidekick {SONG_TONES}"), (21, 20, SONG_TONES),
            (31, 10, f"{LISTEN} Rocksmith Tones --config {HOME}/tones.toml")]
    assert running_elsewhere(rows, {99}) == {TONES, LISTENER}
    assert running_elsewhere(rows[:4], {99}) == {TONES}
    assert running_elsewhere(rows[:2] + rows[4:], {99}) == {LISTENER}
    assert running_elsewhere(rows, {10}) == set()  # (what these started: not elsewhere)


def test_a_listener_of_rs_companions_has_the_pedal():
    assert running_elsewhere([(5, 1, f"{LISTEN} Rocksmith Companion")], {99}) == {TONES, LISTENER}


@pytest.mark.parametrize("command", [f"{HOME}/rs-keylights/.venv/bin/rs-keylights gui", "vim song-tones.md",
                                     f"{HOME}/rs-keylights/.venv/bin/rs-keylights follow", "tail -f sidekick-song-tones.log",
                                     f"{HOME}/dnafx-preset/.venv/bin/dnafx-preset set 51",
                                     "tail -f logs/sidekick-dnafx-preset.log"])
def test_other_programs_arent_taken_for_them(command):
    assert running_elsewhere([(5, 1, command)], {99}) == set()


def test_the_commands_run_here_are_known_as_them():
    made = pedalprograms.commands()
    assert running_elsewhere([(5, 1, " ".join(made[TONES]))], {99}) == {TONES}
    assert running_elsewhere([(5, 1, " ".join(made[LISTENER]))], {99}) == {LISTENER}


def test_the_listener_keeps_its_line_in_sidekicks_conf(tmp_path):
    from rs_keylights import pedaltones
    pedaltones.SIDEKICKS.write_text('dnafx-preset listen --midi-source "Rocksmith Companion" --config /x/my.toml '
                                    '--midi-program-map 0=49,3=187\n')
    listen = pedalprograms.commands()[LISTENER]
    assert listen[listen.index("--config") + 1] == "/x/my.toml"
    assert listen[listen.index("--midi-program-map") + 1] == "0=49,3=187"
    assert listen[listen.index("--midi-source") + 1] == "Rocksmith Tones"
    pedaltones.SIDEKICKS.unlink()  # (sidekicks gone, its settings with it: the pedal does as it did)
    assert pedalprograms.commands()[LISTENER] == listen
    assert pedaltones.listener_setup().program_map == {0: 49, 3: 187}  # (the page's picks too)


@pytest.fixture
def programs(tmp_path):
    rows: list[tuple[int, int, str]] = []
    stand_in = [sys.executable, "-c", STAND_IN]
    made = PedalPrograms(tmp_path / "logs", lambda: list(rows), lambda: {TONES: stand_in, LISTENER: stand_in}, lambda: True,
                         look=0.05)
    made.rows = rows
    yield made
    made.set(False)


def children(programs):
    return {name: program.pid for name, program in programs._ours.items()}


def alive(session):
    found = subprocess.run(["ps", "-ax", "-o", "pgid=", "-o", "stat="], capture_output=True, text=True).stdout.splitlines()
    return any(str(session) == line.split()[0] and not line.split()[1].startswith("Z") for line in found)


def test_both_run_while_wanted_and_nothing_of_them_stays(programs):
    assert programs.info() == {"on": False, "there": True, "said": ""}
    programs.set(True)
    assert until(lambda: programs.info()["said"] == "Running")
    assert until(lambda: all((programs._logs / f"sidekick-{n}.log").read_text() == "up\n" for n in (TONES, LISTENER)))
    pids = children(programs)
    programs.set(True)  # (asked twice: the same two)
    time.sleep(0.3)
    assert children(programs) == pids
    programs.set(False)
    assert not any(alive(pid) for pid in pids.values()) and programs.info()["said"] == ""


def test_one_running_elsewhere_isnt_started_twice(programs):
    programs.rows.append((5, 1, SONG_TONES))
    programs.set(True)
    assert until(lambda: set(children(programs)) == {LISTENER})
    assert "elsewhere" in programs.info()["said"]
    listener = children(programs)[LISTENER]
    programs.rows.append((6, 1, f"{LISTEN} Rocksmith Tones"))  # (sidekicks starts it too, later: ours goes)
    assert until(lambda: not children(programs)) and not alive(listener)
    programs.rows.clear()  # (the game quit, and sidekicks' with it: ours again)
    assert until(lambda: programs.info()["said"] == "Running")


def test_one_that_ends_is_said_and_not_started_again_at_once(tmp_path):
    made = PedalPrograms(tmp_path, lambda: [], lambda: {n: [sys.executable, "-c", "print('Error: no pedal')"]
                                                        for n in (TONES, LISTENER)}, lambda: True, look=0.05)
    made.set(True)
    try:
        assert until(lambda: "stopped: no pedal" in made.info()["said"] and not made._ours)
        time.sleep(0.3)
        assert not made._ours
    finally:
        made.set(False)


def test_they_stop_when_the_page_is_killed(tmp_path):
    script = (f"import sys, time; from pathlib import Path; from rs_keylights.pedalprograms import _Program; "
              f"p = _Program([sys.executable, '-c', {STAND_IN!r}], Path({str(tmp_path / 'a.log')!r})); print(p.pid, flush=True); time.sleep(60)")
    page = subprocess.Popen([sys.executable, "-c", script], stdout=subprocess.PIPE, text=True,
                            env={**os.environ, "PYTHONPATH": os.pathsep.join(sys.path)})
    pid = int(page.stdout.readline())
    assert until(lambda: (tmp_path / "a.log").read_text() == "up\n")
    page.kill()
    page.wait()
    assert until(lambda: not alive(pid))


def test_the_page_turns_them_on_and_keeps_it(server, monkeypatch):  # noqa: F811
    status, answer = call(server, "/api/pedal", {"programs": True})
    assert status == 400 and "dnafx-preset" in answer["error"]  # (not installed)
    stand_in = [sys.executable, "-c", STAND_IN]
    monkeypatch.setattr(server.gui.pedal_programs, "_there", lambda: True)
    monkeypatch.setattr(server.gui.pedal_programs, "_made", lambda: {TONES: stand_in, LISTENER: stand_in})
    _, answer = call(server, "/api/pedal", {"programs": True})
    assert answer["programs"]["on"] and '"pedal_programs": true' in server.gui.settings_file.read_text()
    _, answer = call(server, "/api/pedal", {"programs": False})
    assert not answer["programs"]["on"] and '"pedal_programs": false' in server.gui.settings_file.read_text()
