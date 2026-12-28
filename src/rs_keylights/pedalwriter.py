from __future__ import annotations

import hashlib
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from typing import Any, Callable, Sequence

from . import dnafxtone
from .pedal import NEEDS, SILENT, SILENT_NAME, SLOTS, PedalError, cached_names, remember_names
from .rig import tone_def

# A song's tones as presets on the DNAfx, written as it loads (song-tones, for dnafx-preset's listener to switch to):
# each tone of the arrangement playing whose amp the DNAfx has (dnafxtone) made a preset, in the slots for song
# presets (dnafxtone.SONG_SLOTS), in the order the song plays them. What each slot has is remembered (a file), so a
# preset that's there already isn't written again: a song played again writes nothing. The slots' presets before the
# first write are saved (~/Music/DNAfx backups). No pedal, or one that can't be written: nothing (the rules choose).

STATE = Path.home() / "Library" / "Application Support" / "rs-keylights" / "pedal-song-presets.json"
BACKUPS = Path.home() / "Music" / "DNAfx backups"
SILENT_STATE = STATE.with_name("pedal-silent-preset.json")  # the silent preset written, and where the pedal's were saved
COMMAND = (sys.executable, "-m", "dnafx_preset")
COMMAND_TIMEOUT = 30.0  # seconds a command of dnafx-preset's gets (the 200 presets: about 3.5)
ACK = 0x43  # (the device's answer to a preset written)
RETRY = 60.0  # seconds before trying a pedal again that couldn't be written


def _client() -> Any:
    from dnafx_preset.cli import build_client, build_parser
    return build_client(build_parser().parse_args(["show", "1"]))


def _dnafx_preset(*args: str) -> None:
    """dnafx-preset's command, in a process of its own (hidapi, as for switching: pedal.dnafx_switcher)."""
    child = subprocess.Popen([*COMMAND, *args], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    try:
        out, err = child.communicate(timeout=COMMAND_TIMEOUT)
    except subprocess.TimeoutExpired as exc:
        child.kill()
        raise PedalError("The pedal didn't answer: unplug it and plug it in again") from exc
    if child.returncode:
        if "No module named dnafx_preset" in err:
            raise PedalError(NEEDS)
        said = (err or out).strip().splitlines()
        raise PedalError(said[-1].removeprefix("Error: ") if said else f"dnafx-preset failed ({child.returncode})")


def make_silent(run: Callable[..., None] = _dnafx_preset) -> None:
    """The silent preset (pedal.SILENT) on the pedal, written if it isn't there: all 200 presets saved first, in a new
    folder in BACKUPS (its own to put back: dnafx-preset upload 1 "001-US Clean.bin"), and nothing written if any's
    missing. PedalError if it can't be."""
    names = cached_names()
    if SILENT_STATE.exists() and (names is None or names[1].get(SILENT) == SILENT_NAME):
        return
    try:
        from dnafx_preset.presetdata import PRESET_SIZE
    except ImportError as exc:
        raise PedalError(NEEDS) from exc
    folder = BACKUPS / time.strftime("%Y-%m-%d %H%M%S before the silent preset")
    run("backup", str(folder))
    saved = [path for path in folder.glob("*.bin") if path.stat().st_size == PRESET_SIZE]
    if {path.name[:3] for path in saved} != {f"{slot:03d}" for slot in range(1, SLOTS + 1)}:
        raise PedalError("The pedal's presets weren't all saved: nothing written")
    with tempfile.TemporaryDirectory() as temp:
        file = Path(temp) / "silent.bin"
        file.write_bytes(dnafxtone.silent_preset(SILENT, SILENT_NAME).to_bytes())
        run("upload", str(SILENT), str(file))  # (it reads it back: not the same, it fails)
    SILENT_STATE.parent.mkdir(parents=True, exist_ok=True)
    SILENT_STATE.write_text(json.dumps({"slot": SILENT, "saved": str(folder)}) + "\n")
    remember_names({SILENT: SILENT_NAME})


class PedalWriter:
    def __init__(self, client_factory: Callable[[], Any] = _client, state_file: Path | None = None,
                 backups: Path | None = None, status: Callable[[str], None] = print,
                 clock: Callable[[], float] = time.monotonic):
        self._client_factory = client_factory
        self.state_file, self.backups = state_file or STATE, backups or BACKUPS
        self.status, self.clock = status, clock
        self._failed_at = -RETRY * 2

    def _state(self) -> dict[str, str] | None:
        try:
            data = json.loads(self.state_file.read_text())
        except (OSError, ValueError):
            return None
        return {str(k): str(v) for k, v in data.items()} if isinstance(data, dict) else None

    def _keep(self, state: dict[str, str]) -> None:
        self.state_file.parent.mkdir(parents=True, exist_ok=True)
        temp = self.state_file.with_suffix(".tmp")
        temp.write_text(json.dumps(state, indent=1, sort_keys=True))
        temp.replace(self.state_file)

    def forget(self) -> None:
        """What the slots have isn't known (something else wrote them): each written again when it's wanted."""
        state = self._state()
        if state is not None:
            self._keep({})

    def write(self, rig: Any, arrangement: str, keys: Sequence[str]) -> dict[str, int]:
        """The arrangement's tones (keys: in the order it plays them) the DNAfx has the amps of, as presets in the
        song slots: each tone's slot (none: no such tone, a bass part, no pedal)."""
        a = rig.arrangement(arrangement)
        if a is None or a.path.lower() == "bass" or self.clock() - self._failed_at < RETRY:
            return {}
        made = []
        for key in keys:
            tone = tone_def(a, key)
            amp = tone.gear.get("Amp") if tone is not None else None
            if tone is not None and amp is not None and amp.key in dnafxtone.TWIN_AMPS:
                made.append((key, dnafxtone.convert(tone)))
        if not made:
            return {}
        slots, names = {}, set()
        try:
            client = self._client_factory()
            state = self._state()
            if state is None:  # (the first write: the slots' presets saved first)
                self._save_slots(client)
                state = {}
            for (key, converted), slot in zip(made, dnafxtone.SONG_SLOTS):
                name = dnafxtone.short_name(key, names)
                names.add(name)
                preset = dnafxtone.pedal_preset(converted, slot, name)
                digest = hashlib.sha1(preset.to_bytes()).hexdigest()
                if state.get(str(slot)) != digest:
                    said = client.upload(preset)
                    if not any(command == ACK for command, _data in said):
                        self.status(f"Pedal: slot {slot} not written ({name}): the DNAfx didn't answer")
                        continue
                    state[str(slot)] = digest
                    self._keep(state)
                    remember_names({slot: name})  # (the page's and Launchkey's names: as the pedal has them)
                    self.status(f"Pedal: slot {slot} is {name} now")
                slots[key] = slot
        except Exception as exc:  # (no pedal, or the HID transport missing: the rules choose)
            self._failed_at = self.clock()
            self.status(f"Pedal: presets not written ({exc})")
            return slots
        return slots

    def _save_slots(self, client: Any) -> None:
        presets = {p.slot: p for p in client.read_presets()}
        if len(presets) != 200:
            raise RuntimeError("the DNAfx didn't send its presets")
        folder = self.backups / time.strftime("%Y-%m-%d %H%M%S song slots")
        folder.mkdir(parents=True, exist_ok=True)
        for slot in dnafxtone.SONG_SLOTS:
            (folder / f"{slot:03d}-{presets[slot].name or 'unnamed'}.bin").write_bytes(presets[slot].to_bytes())
        self.status(f"Pedal: slots {dnafxtone.SONG_SLOTS[0]} to {dnafxtone.SONG_SLOTS[-1]} saved in {folder}")
