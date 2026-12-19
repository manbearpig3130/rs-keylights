import threading
import time

import pytest
from fake_rtmidi import fake_rtmidi  # noqa: F401 (a fixture)

from rs_keylights.keyboard import Keyboard, KeyboardError, PolledMidiIn, PortLister, Synth, discard, midi_in


class FakeMidiOut:
    def __init__(self, ports=("IAC Driver Bus 1", "CASIO USB-MIDI")):
        self.ports = list(ports)
        self.opened = None
        self.sent = []
        self.closed = False

    def get_ports(self):
        return self.ports

    def open_port(self, port=0, name=None):
        self.opened = port

    def send_message(self, message):
        self.sent.append(message)

    def close_port(self):
        self.closed = True


def make(ports=("IAC Driver Bus 1", "CASIO USB-MIDI"), now=None):
    out = FakeMidiOut(ports)
    clock = now or [0.0]
    keyboard = Keyboard("casio", 4, midi_out_factory=lambda: out, clock=lambda: clock[0])
    return keyboard, out, clock


def test_silent_lights_on_the_navigate_channel():
    keyboard, out, _clock = make()
    keyboard.open()
    assert out.opened == 1
    assert out.sent == [[0xB3, 7, 0]]
    keyboard.light((60, 64))
    keyboard.unlight((60,))
    assert out.sent[1:] == [[0x93, 60, 100], [0x93, 64, 100], [0x83, 60, 0]]
    assert keyboard.lit == {64}
    keyboard.close()
    assert out.sent[-3:] == [[0x83, 64, 0], [0xB3, 123, 0], [0xB3, 7, 100]]
    assert out.closed


def test_silences_again_now_and_then():
    keyboard, out, clock = make()
    keyboard.open()
    clock[0] = 6.0
    keyboard.light((60,))
    assert out.sent[1:] == [[0xB3, 7, 0], [0x93, 60, 100]]


def test_sound_on_channels_of_its_own():
    keyboard, out, _clock = make()
    keyboard.open()
    keyboard.set_voice(11, 30, 2)
    keyboard.set_voice(13, 28)
    assert out.sent[1:] == [[0xBA, 0, 2], [0xCA, 30], [0xBA, 7, 100], [0xCC, 28], [0xBC, 7, 100]]
    del out.sent[:]
    keyboard.set_voice(11, 30, 2)  # the tone it has (parts played again with other lit keys): not sent again
    assert out.sent == []
    keyboard.set_voice(11, 30, 2, volume=80)  # another volume: just that
    keyboard.set_volume(11, 80)  # (the same: nothing)
    keyboard.set_volume(13, 110)
    assert out.sent == [[0xBA, 7, 80], [0xBC, 7, 110]]
    del out.sent[:]
    keyboard.play(11, (47, 54), 127)
    keyboard.play(13, (47,), 100)
    keyboard.stop(11, (47, 54))
    keyboard.stop(11, (47,))  # already stopped: nothing
    assert out.sent == [[0x9A, 47, 127], [0x9A, 54, 127], [0x9C, 47, 100], [0x8A, 47, 0], [0x8A, 54, 0]]
    del out.sent[:]
    keyboard.all_off()  # the lights' channel, then each sound channel
    assert out.sent == [[0xB3, 123, 0], [0xBA, 123, 0], [0x8C, 47, 0], [0xBC, 123, 0]]


def test_unlighting_an_unlit_key_sends_nothing():
    keyboard, out, _clock = make()
    keyboard.open()
    keyboard.unlight((60,))
    assert out.sent == [[0xB3, 7, 0]]


def test_missing_port():
    keyboard, _out, _clock = make(ports=("IAC Driver Bus 1",))
    with pytest.raises(KeyboardError, match="No MIDI output named 'casio'"):
        keyboard.open()


def test_bad_settings():
    with pytest.raises(ValueError):
        Keyboard(channel=17)
    keyboard, _out, _clock = make()
    keyboard.open()
    with pytest.raises(ValueError, match="not the lights'"):
        keyboard.set_voice(4, 30)
    with pytest.raises(ValueError):
        keyboard.set_voice(11, 128)


def test_lighting_a_lit_key_sends_its_note_on_again():
    # pressing a lit key turns its light off on the keyboard: the next light must reach it
    keyboard, out, _clock = make()
    keyboard.open()
    keyboard.light((60,))
    keyboard.light((60,))
    keyboard.unlight((60,))
    keyboard.unlight((60,))
    assert out.sent[1:] == [[0x93, 60, 100], [0x93, 60, 100], [0x83, 60, 0]]


class FakeMidiIn:
    def __init__(self):
        self.callback, self.opened = None, None

    def get_ports(self):
        return ["IAC Driver Bus 1", "CASIO USB-MIDI"]

    def open_port(self, port=0, name=None):
        self.opened = port

    def set_callback(self, func, data=None):
        self.callback = func

    def close_port(self):
        self.opened = None


def test_keys_pressed_on_the_keyboard_are_heard_but_not_its_own_notes_played_back():
    out, midi_in = FakeMidiOut(), FakeMidiIn()
    keyboard = Keyboard(midi_out_factory=lambda: out, midi_in_factory=lambda: midi_in)
    keyboard.open()
    assert midi_in.opened == 1
    keyboard.set_voice(11, 81)
    for message in ([0x93, 60, 100], [0x9A, 60, 100], [0x80, 60, 0], [0x90, 62, 0]):  # lights, sound, offs
        midi_in.callback((message, 0.0), None)
    assert not keyboard.pressed()
    midi_in.callback(([0x90, 64, 90], 0.0), None)  # a key pressed (the keyboard's own channel, 1)
    assert keyboard.pressed() and not keyboard.pressed()
    keyboard.close()
    assert midi_in.opened is None
    assert Keyboard(midi_out_factory=lambda: FakeMidiOut())._in_factory is None  # a stand-in output: no input


def test_keys_held_on_another_keyboard_light_first_and_give_the_songs_lights_back():
    keyboard, out, _clock = make()
    keyboard.open()
    keyboard.light((48, 52, 55, 60))  # the song lights all 4
    out.sent.clear()
    keyboard.hold((72,))  # played on the Launchkey: the song's highest goes dark for it
    assert out.sent == [[0x83, 60, 0], [0x93, 72, 100]] and keyboard.pressed()
    assert keyboard.lit == {48, 52, 55, 60}  # (still the song's, as a show sees them)
    keyboard.hold((55,))  # one the song lights too: lit once, and its 60 stays dark
    keyboard.unlight((48,))  # the song moves on: its 60 has room again
    keyboard.light((50,))
    out.sent.clear()
    keyboard.let_go((72, 55))
    assert out.sent == [[0x83, 72, 0], [0x93, 60, 100]]  # 55 stays: the song lights it
    keyboard.hold((61, 62, 63, 64, 65))  # 5 held: the latest 4 light, and none of the song's
    assert sorted(keyboard._on) == [62, 63, 64, 65]
    keyboard.let_go_all()
    assert sorted(keyboard._on) == [50, 52, 55, 60] and not keyboard.holding


def test_notes_from_another_keyboard_sound_on_a_channel_of_their_own():
    keyboard, out, _clock = make()
    keyboard.open()
    keyboard.set_voice(1, 0, 2, ours=False)  # the keyboard's own part: its own keys still count as pressed
    out.sent.clear()
    keyboard.sound(1, 60, 90)
    keyboard.control(1, 64, 127)  # its sustain pedal
    keyboard.control(1, 1, 90)  # and modulation
    keyboard.sound(1, 60, 0)
    keyboard.sound(1, 62, 0)  # never played: nothing
    keyboard.sound(1, 64, 70)
    assert out.sent == [[0x90, 60, 90], [0xB0, 64, 127], [0xB0, 1, 90], [0x80, 60, 0], [0x90, 64, 70]] and keyboard.holding
    out.sent.clear()
    keyboard.let_go_all()  # only what it played: no All Notes Off on the keyboard's own part
    assert out.sent == [[0x80, 64, 0], [0xB0, 1, 0], [0xB0, 64, 0]] and not keyboard.holding  # pedal up, none
    keyboard.close()
    with pytest.raises(KeyboardError):
        keyboard.sound(1, 60, 90)  # closed


def test_a_midi_input_is_read_from_a_thread_of_ours():
    class Port:  # python-rtmidi's input, asked for what came
        def __init__(self):
            self.waiting, self.opened = [([0x90, 60, 90], 0.0)], None

        def get_ports(self):
            return ["CASIO USB-MIDI"]

        def open_port(self, port=0, name=None):
            self.opened = port

        def get_message(self):
            return self.waiting.pop(0) if self.waiting else None

        def close_port(self):
            self.opened = None

    port, heard = Port(), []
    done = threading.Event()
    midi_in = PolledMidiIn(port)
    midi_in.set_callback(lambda event, data=None: (heard.append(event), done.set()))
    midi_in.open_port(0)
    assert done.wait(1) and heard == [([0x90, 60, 90], 0.0)]
    midi_in.close_port()
    assert port.opened is None


def test_a_song_channels_bend_and_vibrato_go_back_as_everything_stops():
    out = FakeMidiOut()
    keyboard = Keyboard(midi_out_factory=lambda: out)
    keyboard.open()
    keyboard.bend(11, 1.0)  # a semitone up: half the range
    keyboard.modulate(11, 64)
    assert out.sent[-2:] == [[0xEA, 0, 96], [0xBA, 1, 64]]
    keyboard.all_off()
    assert [0xEA, 0, 64] in out.sent and out.sent.index([0xBA, 1, 0]) > out.sent.index([0xEA, 0, 64])


def test_another_midi_device_sounds_notes_on_its_channel_with_its_own_sound():
    class Out(FakeMidiOut):
        def get_ports(self):
            return ["IAC Driver Bus 1", "monologue SOUND"]

    out = Out()
    synth = Synth("monologue", midi_out_factory=lambda: out)  # (found by part of its name)
    synth.open()
    assert out.opened == 1
    synth.set_voice(1, 30, 0, volume=90)  # (its own sound: just the volume)
    synth.program(1, 11)  # its program 12
    synth.play(1, (40, 47), 100)
    synth.bend(1, 2.0)
    synth.all_off()
    assert out.sent == [[0xB0, 7, 90], [0xC0, 11], [0x90, 40, 100], [0x90, 47, 100], [0xE0, 127, 127], [0x80, 40, 0],
                        [0x80, 47, 0], [0xB0, 123, 0], [0xE0, 0, 64], [0xB0, 1, 0]]

    def gone(message):
        raise OSError("unplugged")

    out.send_message = gone
    synth.play(1, (40,), 100)  # (unplugged: nothing, the rest goes on)
    with pytest.raises(KeyboardError):
        Synth("Korg minilogue", midi_out_factory=lambda: out).open()


def test_a_guitars_keys_heard_light_first():
    out = FakeMidiOut()
    keyboard = Keyboard(midi_out_factory=lambda: out)
    keyboard.open()
    keyboard.light((60, 64, 67, 72))  # the song's: all four
    keyboard.hear((40, 47))  # a guitar's: first, the song's lowest in the room left
    assert keyboard._on == {40, 47, 60, 64}  # (what's lit)
    keyboard.hear(())
    assert keyboard._on == {60, 64, 67, 72}


def test_a_channels_bend_range_is_set_once_and_its_bends_scaled_to_it():
    out = FakeMidiOut()
    keyboard = Keyboard(midi_out_factory=lambda: out)
    keyboard.open()
    keyboard.bend_range(11, 5)
    rpn = [[0xBA, 101, 0], [0xBA, 100, 0], [0xBA, 6, 5], [0xBA, 38, 0], [0xBA, 101, 127], [0xBA, 100, 127]]
    assert out.sent[-6:] == rpn
    sent = len(out.sent)
    keyboard.bend_range(11, 5)  # (as it is: nothing sent)
    assert len(out.sent) == sent
    keyboard.bend(11, 2.5)  # (half its range up)
    assert out.sent[-1] == [0xEA, 0, 96]
    keyboard.bend(12, 2.5)  # (another channel's: 2, the most)
    assert out.sent[-1] == [0xEB, 127, 127]
    keyboard.bend_range(11, 99)  # (24 at most)
    assert out.sent[-4] == [0xBA, 6, 24]
    keyboard.close()
    assert [0xBA, 6, 2] in out.sent[-12:]  # (as it starts, as it closes)


def test_a_channels_tone_chosen_keeping_its_volume_keeps_the_one_it_has():
    out = FakeMidiOut()
    keyboard = Keyboard(midi_out_factory=lambda: out)
    keyboard.open()
    keyboard.set_voice(10, 0, 120, volume=60)  # (a drum part at 60)
    keyboard.set_voice(10, 16, 120, volume=None)  # (a drum struck on the page, its kit chosen: its volume kept)
    assert out.sent[-3:] == [[0xB9, 0, 120], [0xC9, 16], [0xB9, 7, 60]]
    keyboard.set_voice(12, 5, volume=None)  # (a channel with none yet: the usual)
    assert out.sent[-1] == [0xBB, 7, 100]


def test_a_spare_channel_borrowed_is_made_like_the_parts_and_its_volume_follows():
    out = FakeMidiOut()
    keyboard = Keyboard(midi_out_factory=lambda: out)
    keyboard.open()
    keyboard.set_voice(11, 30, 0, volume=90)
    keyboard.bend_range(11, 5)
    sent = len(out.sent)
    keyboard.borrow(5, 11)  # (a note of its own: its tone, volume and bend range)
    assert out.sent[sent:sent + 3] == [[0xB4, 0, 0], [0xC4, 30], [0xB4, 7, 90]]
    assert out.sent[sent + 3:] == [[0xB4, 101, 0], [0xB4, 100, 0], [0xB4, 6, 5], [0xB4, 38, 0], [0xB4, 101, 127],
                                   [0xB4, 100, 127]]
    sent = len(out.sent)
    keyboard.borrow(5, 11)  # (as it is: nothing sent)
    assert len(out.sent) == sent
    keyboard.set_volume(11, 50)  # (the part's fader: the note on the spare follows it)
    assert out.sent[sent:] == [[0xBA, 7, 50], [0xB4, 7, 50]]
    keyboard.bend(5, 2.5)  # (scaled to the range it was given)
    assert out.sent[-1] == [0xE4, 0, 96]


def test_each_midi_client_made_is_deleted_once_its_done_with(fake_rtmidi):
    """python-rtmidi deletes one only with its delete(): on Linux each is one of the ALSA sequencer's 64 for programs,
    till the program ends."""
    with pytest.raises(KeyboardError, match="No MIDI output named"):  # not there: what looked for it deleted
        Keyboard().open()
    with pytest.raises(KeyboardError):
        Synth("monologue").open()
    assert len(fake_rtmidi.made) == 2 and not fake_rtmidi.live
    fake_rtmidi.outputs = fake_rtmidi.inputs = ["IAC Driver Bus 1", "CASIO USB-MIDI"]
    keyboard, synth = Keyboard(), Synth("IAC Driver Bus 1")
    keyboard.open()
    synth.open()
    assert [c.kind for c in fake_rtmidi.live] == ["out", "in", "out"]  # (the keyboard's output and input, the synth's)
    keyboard.close()
    synth.close()
    assert not fake_rtmidi.live and not fake_rtmidi.misused
    discard(FakeMidiOut())  # (a stand-in without a delete(): closed only)


def test_a_midi_input_is_deleted_only_once_its_thread_stops_asking_for_messages(fake_rtmidi, monkeypatch):
    fake_rtmidi.inputs = ["CASIO USB-MIDI"]
    port = midi_in(0.001)
    port.open_port(0)
    discard(port)
    assert fake_rtmidi.made[0].deleted and not fake_rtmidi.misused
    port = midi_in(0.001)
    from_itself, inside = threading.Event(), threading.Event()

    def heard(_event, _data=None):  # (a callback closing it: not waited for from its own thread)
        if not inside.is_set():
            inside.set()
            discard(port)
            assert not fake_rtmidi.made[1].deleted  # (still asking: deleted by its thread as it ends)
            from_itself.set()

    port.set_callback(heard)
    port.open_port(0)
    port._port.get_message = lambda: ([0x90, 60, 90], 0.0)
    assert from_itself.wait(1) and _deleted(fake_rtmidi.made[1])
    discard(port)  # (again, from elsewhere: nothing more to do)
    assert not fake_rtmidi.misused

    monkeypatch.setattr("rs_keylights.keyboard.STOP_WAIT", 0.01)
    port, held, letting_go = midi_in(0.001), threading.Event(), threading.Event()

    def held_up(_event, _data=None):  # (a remote's keys waiting for the page, say)
        held.set()
        letting_go.wait(2)

    port.set_callback(held_up)
    port.open_port(0)
    port._port.get_message = lambda: ([0x90, 60, 90], 0.0)
    assert held.wait(1)
    discard(port)  # its thread not stopped within STOP_WAIT: not deleted yet...
    assert not fake_rtmidi.made[2].deleted
    letting_go.set()  # ...but by its thread, as it ends
    assert _deleted(fake_rtmidi.made[2]) and not fake_rtmidi.misused


def _deleted(client, wait: float = 1.0) -> bool:
    end = time.monotonic() + wait
    while not client.deleted and time.monotonic() < end:
        time.sleep(0.001)
    return client.deleted


def test_the_midi_outputs_there_are_are_asked_of_one_client_kept(fake_rtmidi):
    outputs = PortLister(lambda: fake_rtmidi.MidiOut())
    assert [outputs() for _ in range(100)] == [[]] * 100  # (looked for every 3 s: one client for all of them)
    fake_rtmidi.outputs = ["CASIO USB-MIDI"]
    assert outputs() == ["CASIO USB-MIDI"] and len(fake_rtmidi.made) == 1  # (one plugged in later: seen)

    def gone():
        raise RuntimeError("MidiOutAlsa::getPortCount")
    fake_rtmidi.made[0].get_ports = gone  # failing: deleted, and another made next time
    with pytest.raises(RuntimeError):
        outputs()
    assert not fake_rtmidi.live and outputs() == ["CASIO USB-MIDI"] and len(fake_rtmidi.live) == 1
    outputs.close()
    assert not fake_rtmidi.live and not fake_rtmidi.misused
