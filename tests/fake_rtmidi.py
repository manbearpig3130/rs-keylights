"""A stand-in for python-rtmidi (no MIDI), counting the MIDI clients made and deleted: python-rtmidi 1.5 deletes one
only with its delete(), never as it's let go of, and on Linux each is one of the ALSA sequencer's 64 for programs."""

from __future__ import annotations

import sys
import types

import pytest


class FakeRtmidi(types.ModuleType):
    def __init__(self) -> None:
        super().__init__("rtmidi")
        self.outputs: list[str] = []  # the system's MIDI outputs, by name (a test plugs them in and out)
        self.inputs: list[str] = []
        self.made: list[_Client] = []
        self.misused: list[str] = []  # anything asked of a client once deleted (python-rtmidi would crash)
        fake = self

        class MidiOut(_Client):
            def __init__(self, name: str | None = None, **_kwargs: object) -> None:
                super().__init__(fake, "out")

            def get_ports(self) -> list[str]:
                self._check("get_ports")
                return list(fake.outputs)

            def send_message(self, message: list[int]) -> None:
                self._check("send_message")

        class MidiIn(_Client):
            def __init__(self, name: str | None = None, **_kwargs: object) -> None:
                super().__init__(fake, "in")

            def get_ports(self) -> list[str]:
                self._check("get_ports")
                return list(fake.inputs)

            def get_message(self) -> None:
                self._check("get_message")
                return None

            def set_callback(self, func: object, data: object = None) -> None:
                self._check("set_callback")

        self.MidiOut, self.MidiIn = MidiOut, MidiIn

    @property
    def live(self) -> list[_Client]:
        """The clients made and not deleted: the system's, taken."""
        return [client for client in self.made if not client.deleted]


class _Client:
    def __init__(self, fake: FakeRtmidi, kind: str) -> None:
        self._fake, self.kind = fake, kind
        self.opened: int | None = None
        self.deleted = False
        fake.made.append(self)

    def _check(self, what: str) -> None:
        if self.deleted:
            self._fake.misused.append(f"{self.kind}.{what}")

    def open_port(self, port: int = 0, name: str | None = None) -> None:
        self._check("open_port")
        self.opened = port

    def close_port(self) -> None:
        self._check("close_port")
        self.opened = None

    def delete(self) -> None:
        self._check("delete")
        self.deleted = True


@pytest.fixture
def fake_rtmidi(monkeypatch: pytest.MonkeyPatch) -> FakeRtmidi:
    """python-rtmidi as the stand-in, and the page's list of MIDI outputs a new one, asking it."""
    from rs_keylights import gui, keyboard

    fake = FakeRtmidi()
    monkeypatch.setitem(sys.modules, "rtmidi", fake)
    monkeypatch.setattr(gui, "midi_outputs", keyboard.PortLister(keyboard._default_midi_out))
    return fake
