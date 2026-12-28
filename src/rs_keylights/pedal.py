from __future__ import annotations

import json
import math
import os
import re
import subprocess
import sys
import threading
import time
from pathlib import Path
from typing import Callable

from . import homes

# The guitar's pedal, a Harley Benton DNAfx GiT (the Core too): its presets switched over USB by dnafx-preset
# (~/git/dnafx-preset, installed with: uv pip install --python .venv/bin/python -e ~/git/dnafx-preset), and their
# names read from the pedal itself (kept in NAMES_CACHE, which writing presets to it updates too; else from a backup
# the DNAfx editor saved, a .bhb file). dnafx-preset's own listener (RS Re-ARMed's sidekick,
# following the song's tones: song-tones', or RS Companion's) switches it too: its log says to what.

SLOTS = 200
SILENT, SILENT_NAME = 1, "SILENT"  # the preset with no sound, for when Rocksmith's own tone is heard (guitartone; the
# user's choice: P001, US Clean, never used), and its name on the pedal
NEEDS = "Needs dnafx-preset: uv pip install --python .venv/bin/python -e ~/git/dnafx-preset"
BACKUP_FOLDERS = ("Music", "Documents", "Desktop", "Downloads")  # where a backup's looked for (the newest)
BACKUP_PRESETS = b"HB80_PRESET"  # a backup's presets: after this, a record each (its number, then its name)
FIRST_NAME, RECORD, NAME = 0x122, 194, 16  # bytes: the first one's name after it, each record, a name at most
SIDEKICK_LOG = homes.rearmed_home() / "logs" / "sidekick-dnafx-preset.log"
SWITCHED = re.compile(rb"[Ss]witched to slot (\d+)")  # (or "Hold off: switched to slot 51")
LOG_TAIL = 8192  # bytes of its log read, for the last switch
SWITCH = (sys.executable, "-m", "dnafx_preset", "set")  # dnafx-preset switching it (the slot after)
SWITCH_TIMEOUT = 3.0  # seconds it gets
# While this file's there, dnafx-preset's listener keeps the tone as it is, not switching with the song's tones (its
# --hold-file); once it's gone, it switches to the tone it held back
HOLD_FILE = Path.home() / ".config" / "dnafx-preset" / "hold"
# The presets' names as read from the pedal (dnafx-preset names), and as written to it since (rs-keylights' song presets)
NAMES_CACHE = Path.home() / "Library" / "Caches" / "rs-keylights" / "dnafx-names.json"
NAMES = (sys.executable, "-m", "dnafx_preset", "names")
NAMES_TIMEOUT = 15.0  # seconds reading them gets (about 3.5 s: the 200 presets)


def read_pedal_names() -> dict[int, str]:
    """The presets' names read from the pedal (dnafx-preset, in a process of its own: hidapi, as for switching), and
    kept in NAMES_CACHE. PedalError if it can't be read."""
    child = subprocess.Popen(list(NAMES), stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    try:
        out, err = child.communicate(timeout=NAMES_TIMEOUT)
    except subprocess.TimeoutExpired as exc:
        child.kill()
        raise PedalError("The pedal didn't send its presets' names") from exc
    try:
        names = {int(slot): str(name) for slot, name in json.loads(out).items()}
    except (ValueError, AttributeError) as exc:
        if "No module named dnafx_preset" in err:
            raise PedalError(NEEDS) from exc
        said = (err or out).strip().splitlines()
        raise PedalError(said[-1].removeprefix("Error: ") if said else "dnafx-preset failed") from exc
    if len(names) != SLOTS:
        raise PedalError(f"The pedal sent {len(names)} presets' names, not {SLOTS}")
    remember_names(names, every=True)
    return names


def remember_names(names: dict[int, str], every: bool = False) -> None:
    """Presets' names as the pedal has them now (every: all of them, read from it; else some just written to it)."""
    kept: dict[str, str] = {}
    if not every:
        try:
            kept = dict(json.loads(NAMES_CACHE.read_text()).get("names", {}))
        except (OSError, ValueError, AttributeError):
            return  # (not read from the pedal yet: a few names alone aren't kept)
    kept.update({str(slot): name for slot, name in names.items()})
    NAMES_CACHE.parent.mkdir(parents=True, exist_ok=True)
    temp = NAMES_CACHE.with_suffix(".tmp")
    temp.write_text(json.dumps({"read": time.time(), "names": kept}))
    temp.replace(NAMES_CACHE)


def cached_names() -> tuple[float, dict[int, str]] | None:
    """The names kept from the pedal, and when they changed (their file's time); None: not read from it yet."""
    try:
        changed = NAMES_CACHE.stat().st_mtime
        names = {int(slot): str(name) for slot, name in json.loads(NAMES_CACHE.read_text()).get("names", {}).items()}
    except (OSError, ValueError, AttributeError):
        return None
    return (changed, names) if names else None


class PedalError(RuntimeError):
    pass


def preset_names(path: Path) -> dict[int, str]:
    """The presets' names in a DNAfx editor's backup, by slot (1 to 200); {} if it isn't one (or can't be read)."""
    try:
        data = path.read_bytes()
    except OSError:
        return {}
    start = data.find(BACKUP_PRESETS)
    if start < 0:
        return {}
    names: dict[int, str] = {}
    for i in range(SLOTS):
        at = start + FIRST_NAME + i * RECORD
        if at + NAME > len(data) or int.from_bytes(data[at - 2:at], "little") != i:  # (its number before its name)
            return names if i else {}
        names[i + 1] = data[at:at + NAME].split(b"\0")[0].decode("latin-1").strip()
    return names


def find_backup(home: Path | None = None) -> Path | None:
    """The newest DNAfx editor backup in the usual folders, or None."""
    home = home or Path.home()
    found: list[tuple[float, Path]] = []
    for folder in BACKUP_FOLDERS:
        try:
            found += [(path.stat().st_mtime, path) for path in (home / folder).glob("*.bhb")]
        except OSError:
            continue
    return max(found)[1] if found else None


def logged_slot(log: Path, since: int = 0) -> int | None:
    """The slot dnafx-preset's listener switched to last, from its log (what it has from since on; None: none said)."""
    try:
        with open(log, "rb") as file:
            file.seek(max(file.seek(0, os.SEEK_END) - LOG_TAIL, since))
            said = SWITCHED.findall(file.read())
    except OSError:
        return None
    return int(said[-1]) if said else None


def dnafx_switcher() -> Callable[[int], None]:
    """Switches a DNAfx GiT to a slot with dnafx-preset (its HID transport: no sudo), in a process of its own (and
    killed after SWITCH_TIMEOUT): hidapi keeps Python's lock while it talks to the pedal, so a call that hangs would
    hang every thread here, and on macOS it's only safe from the one thread (switching here, it'd be a new one each
    time)."""

    def switch(slot: int) -> None:
        child = subprocess.Popen([*SWITCH, str(slot)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        try:
            out, err = child.communicate(timeout=SWITCH_TIMEOUT)
        except subprocess.TimeoutExpired as exc:
            child.kill()
            raise PedalError("The pedal didn't answer: unplug it and plug it in again") from exc
        if child.returncode:
            if "No module named dnafx_preset" in err:
                raise PedalError(NEEDS)
            said = (err or out).strip().splitlines()
            raise PedalError(said[-1].removeprefix("Error: ") if said else f"dnafx-preset failed ({child.returncode})")

    return switch


class Pedal:
    """The pedal's presets: switch(slot) switches it (after a wait: the last one asked for, so turning through them
    switches to the one turned to), back() to the one it was on before. slot is the one it's on as far as it's
    known: the last switched to, here or by dnafx-preset's listener (its log); None, not known. hold(True) keeps
    the listener from switching it with the song's tones (held: whether it's keeping it)."""

    def __init__(self, switcher: Callable[[int], None] | None = None, backup: Path | None = None,
                 log: Path | None = None, clock: Callable[[], float] = time.time, hold_file: Path | None = None,
                 make_silent: Callable[[], None] = lambda: None) -> None:
        self._make_silent = make_silent  # (sees to it that SILENT is, before it's switched to)
        self._hold_file = hold_file or HOLD_FILE
        self._switcher = switcher or dnafx_switcher()
        self._log, self._clock = log or SIDEKICK_LOG, clock
        self._lock = threading.Lock()
        self._timer: threading.Timer | None = None
        self._sending = threading.Lock()  # (one switch at a time)
        self._backup, self._names = backup, None  # (read once they're wanted)
        self._cached: tuple[float, dict[int, str]] | None = None  # (the pedal's own, as last read from their file)
        self._slot: int | None = None  # the one it's on, or going to
        self._on: int | None = None  # the one it was last switched to
        self._previous: int | None = None  # and the one before
        self._at = -math.inf  # when it was last switched here (the clock's: the log's times are the same)
        self._log_seen: float | None = None
        self._log_end = 0  # (how much of it's been read)
        self._insisting = False  # the switch asked for goes ahead whatever the listener does before it
        self.error: str | None = None

    @property
    def backup(self) -> Path | None:
        """The backup the names are from (the newest found, if none was given)."""
        self._read_names()
        return self._backup

    def use_backup(self, backup: Path | None) -> None:
        """The names from another backup (None: the newest found)."""
        with self._lock:
            self._backup, self._names = backup, None

    def name(self, slot: int | None) -> str:
        return self._read_names().get(slot, "") if slot is not None else ""

    def names(self) -> dict[int, str]:
        return dict(self._read_names())

    @property
    def slot(self) -> int | None:
        with self._lock:
            self._notice()
            return self._slot

    @property
    def previous(self) -> int | None:
        with self._lock:
            self._notice()
            return self._previous

    @property
    def held(self) -> bool:
        return self._hold_file.exists()

    def hold(self, on: bool) -> bool:
        """The listener keeping the tone as it is (on), or switching with the song's tones again; held now."""
        try:
            if on:
                self._hold_file.parent.mkdir(parents=True, exist_ok=True)
                self._hold_file.touch()
            else:
                self._hold_file.unlink(missing_ok=True)
        except OSError as exc:
            raise PedalError(f"Can't {'hold' if on else 'release'} the pedal's tone: {exc}") from exc
        return self.held

    def switch(self, slot: int, wait: float = 0.0, insist: bool = False) -> int:
        """Switches to a slot (1 to SLOTS) once wait is up, if no other's asked for by then, nor switched to by the
        listener (insist: even so); the slot."""
        return self._ask_for(min(max(int(slot), 1), SLOTS), wait, insist)

    def silence(self) -> None:
        """Switches to the silent preset (made first, if it isn't there yet). The one before stays as it was: back()
        and switching to another know nothing of it."""
        self._ask_for(SILENT, 0.0, True, silent=True)

    def _ask_for(self, slot: int, wait: float, insist: bool, silent: bool = False) -> int:
        with self._lock:
            self._notice()
            self._slot, self._at, self._insisting = slot, self._clock(), insist
            if self._timer is not None:
                self._timer.cancel()
            self._timer = threading.Timer(wait, self._send, args=(slot, silent))
            self._timer.daemon = True
            self._timer.start()
        return slot

    def back(self) -> int | None:
        """Switches back to the slot it was on before (None: none known)."""
        previous = self.previous
        return None if previous is None else self.switch(previous)

    def close(self) -> None:
        with self._lock:
            if self._timer is not None:
                self._timer.cancel()

    def _send(self, slot: int, silent: bool = False) -> None:
        with self._sending:
            if not self._still_wanted(slot):
                return
            try:
                if silent:
                    self._make_silent()  # (the first time, some seconds: another may be asked for meanwhile)
                    if not self._still_wanted(slot):
                        return
                self._switcher(slot)
            except Exception as exc:  # (not plugged in, or dnafx-preset missing: said, on the page and the Launchkey)
                with self._lock:
                    self.error = str(exc) or type(exc).__name__
                return
            with self._lock:
                self.error = None
                self._insisting = False
                if not silent:
                    self._switched(slot)

    def _still_wanted(self, slot: int) -> bool:
        """Whether a slot's still the one to switch to: no other asked for since, or switched to by the listener."""
        with self._lock:
            self._notice()
            return slot == self._slot

    def _switched(self, slot: int) -> None:
        if slot != self._on:
            self._previous, self._on = self._on, slot

    def _notice(self) -> None:
        """(Locked.) dnafx-preset's listener switching it since it was switched here: to what its log says."""
        try:
            stat = os.stat(self._log)
        except OSError:
            return
        changed = stat.st_mtime
        if changed == self._log_seen:
            return
        since = self._log_end if stat.st_size > self._log_end else 0  # (what it's said since it was last read: a
        # tone held back is said too; shorter: started again)
        self._log_seen, self._log_end = changed, stat.st_size
        if changed <= self._at:
            return
        slot = logged_slot(self._log, since)
        if slot is not None and 1 <= slot <= SLOTS:
            if not self._insisting:
                self._slot, self._at = slot, changed
            self._switched(slot)

    @property
    def names_version(self) -> float:
        """When the names last changed (their file's time, read from the pedal); 0: the backup's."""
        cached = cached_names()
        return cached[0] if cached else 0.0

    def refresh_names(self) -> dict[int, str]:
        """The names read from the pedal again (a few seconds). PedalError if it can't be read."""
        names = read_pedal_names()
        with self._lock:
            self._cached = (self.names_version, names)
        return names

    def _read_names(self) -> dict[int, str]:
        try:
            changed = NAMES_CACHE.stat().st_mtime
        except OSError:
            changed = None
        if changed is not None:  # (read from the pedal: those, read again only when their file changes)
            with self._lock:
                if self._cached is not None and self._cached[0] == changed:
                    return self._cached[1]
            cached = cached_names()
            if cached is not None:
                with self._lock:
                    self._cached = cached
                return cached[1]
        with self._lock:
            if self._names is None:
                if self._backup is None:
                    self._backup = find_backup()
                self._names = preset_names(self._backup) if self._backup is not None else {}
            return self._names
