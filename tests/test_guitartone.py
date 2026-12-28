import json
import time

import pytest
from conftest import FakeRiffLoop

from rs_keylights import guitartone, pedal as pedal_module
from rs_keylights.guitartone import GuitarTone, GuitarToneError
from rs_keylights.pedal import Pedal


@pytest.fixture
def rig(tmp_path, monkeypatch):
    monkeypatch.setattr(guitartone, "RELEASED", 0.15)
    switched, game = [], FakeRiffLoop()
    pedal = Pedal(switched.append, log=tmp_path / "listener.log")
    return pedal, game, switched, tmp_path / "guitar-tone.json"


def wait_for(ready, seconds=2.0):
    deadline = time.monotonic() + seconds
    while not ready() and time.monotonic() < deadline:
        time.sleep(0.01)
    return ready()


def test_which_tone_its_on_and_the_volumes_outlive_rs_keylights(rig):
    pedal, game, switched, file = rig
    game.guitar_levels = (60.0, 0.0)
    pedal.switch(51)
    assert wait_for(lambda: switched == [51])
    tone = GuitarTone(pedal, game, file)
    tone.pedal(187)  # (on the pedal's already: nothing)
    tone.game()
    assert game.guitar_levels == (60.0, 100.0)
    again = GuitarTone(Pedal(switched.append), game, file)  # (started again)
    assert again.on and again.slot == 51 and not again.held
    again.pedal()
    assert game.guitar_levels == (0.0, 0.0) and wait_for(lambda: switched == [51, 1, 51])
    file.write_text(json.dumps({"on": True}))  # (not one of these: as if there were none)
    assert not GuitarTone(pedal, game, file).on


def test_the_game_gone_changes_nothing_and_going_back_waits_for_it(rig):
    pedal, game, switched, file = rig
    tone = GuitarTone(pedal, game, file)
    game.gone = True
    with pytest.raises(GuitarToneError, match="didn't answer"):
        tone.game()
    game.gone, game.guitar_levels = False, None
    with pytest.raises(GuitarToneError, match="update the rs-keylights mod"):
        tone.game()
    assert not tone.on and switched == [] and not pedal.held
    game.guitar_levels = (80.0, 80.0)
    tone.game()
    game.gone = True
    tone.pedal(fallback=187)  # (which preset it was on was never known)
    assert not tone.on and wait_for(lambda: switched[-1:] == [187]) and game.guitar_levels == (80.0, 80.0)
    game.gone = False
    GuitarTone(pedal, game, file).look(game.status())  # (even started again since)
    assert game.guitar_levels == (0.0, 0.0)


@pytest.mark.parametrize("chosen", (None, 187))
def test_the_tone_the_listener_held_back_comes_first_but_not_over_a_preset_asked_for(rig, tmp_path, chosen):
    pedal, game, switched, file = rig
    log = tmp_path / "listener.log"
    log.write_text("Switched to slot 51\n")
    tone = GuitarTone(pedal, game, file)
    assert pedal.slot == 51
    tone.game()
    assert wait_for(lambda: switched == [1])
    with log.open("a") as f:
        f.write("Holding the tone: not switching to slot 68\n")
    assert pedal.slot == 1  # (what it said before that: old)
    tone.pedal(chosen)
    assert not pedal_module.HOLD_FILE.exists()
    time.sleep(0.05)
    with log.open("a") as f:
        f.write("Hold off: switched to slot 68\n")
    time.sleep(0.25)
    assert switched == ([1] if chosen is None else [1, 187]) and pedal.slot == (chosen or 68)
