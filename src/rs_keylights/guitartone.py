from __future__ import annotations

import json
import threading
import time
from pathlib import Path
from typing import Any

from .pedal import SILENT, Pedal
from .riffloop import GameLoop, RiffLoop

# The guitar heard with Rocksmith's own tone, or the pedal's. On Rocksmith's: the pedal on its silent preset (SILENT),
# dnafx-preset's listener kept from switching it with the song's tones, and the game's Guitar and Bass volumes (its
# mixer's, through riffloop) back where they were. On the pedal's: those at 0, the pedal on its preset again, and the
# listener as it was. The game keeps its volumes with the profile, so what they were is kept here, in a file: rs-keylights
# started again still knows it, and which tone it's on.

FULL = 100.0  # a volume that was never seen above 0 (the game's guitar muted from the start): what it goes to
RELEASED = 0.4  # seconds the listener gets, let go, to switch to the tone it held back (it looks every 0.25)
AGAIN = 0.05  # seconds before the mod's asked again (its first answer hasn't the volumes: the game's next frame has)


class GuitarToneError(RuntimeError):
    pass


class GuitarTone:
    def __init__(self, pedal: Pedal, riff_loop: RiffLoop, state_file: Path) -> None:
        self._pedal, self._riff_loop, self._file = pedal, riff_loop, state_file
        self._lock = threading.RLock()
        self.on = False  # Rocksmith's tone
        self.slot: int | None = None  # the pedal's preset it goes back to
        self.held = False  # the pedal's tone was held already (its listener not let go, going back)
        self.levels = (0.0, 0.0)  # the game's Guitar and Bass volumes, as last above 0
        self.owed = False  # the game's volumes still to be put at 0 (it didn't answer, going back to the pedal's)
        try:
            kept = json.loads(state_file.read_text())
            guitar, bass = (min(max(float(v), 0.0), 100.0) for v in kept["levels"])
            slot = kept["slot"]
            self.slot = slot if isinstance(slot, int) else None
            self.on, self.held, self.owed = kept["on"] is True, kept["held"] is True, kept["owed"] is True
            self.levels = (guitar, bass)
        except (OSError, ValueError, TypeError, KeyError):
            pass

    def _keep(self) -> None:
        self._file.parent.mkdir(parents=True, exist_ok=True)
        temp = self._file.with_suffix(".tmp")
        temp.write_text(json.dumps({"on": self.on, "slot": self.slot, "held": self.held, "levels": list(self.levels),
                                    "owed": self.owed}) + "\n")
        temp.replace(self._file)

    def _seen(self, now: tuple[float, float]) -> None:
        """The game's volumes as they are: those above 0, kept."""
        self.levels = tuple(new if new > 0 else was for new, was in zip(now, self.levels))  # type: ignore[assignment]

    def game(self) -> None:
        """Rocksmith's tone. Nothing's changed if the game doesn't answer."""
        with self._lock:
            if self.on:
                return
            said = self._riff_loop.status()
            if said is not None and said.guitar is None:
                time.sleep(AGAIN)
                said = self._riff_loop.status()
            if said is None:
                raise GuitarToneError("Rocksmith didn't answer: needs its rs-keylights mod")
            if said.guitar is None:
                raise GuitarToneError("Guitar volume: update the rs-keylights mod")
            self._seen(said.guitar)
            guitar, bass = (level or FULL for level in self.levels)
            slot, held = self._pedal.slot, self._pedal.held
            self._pedal.hold(True)
            if self._riff_loop.guitar(guitar, bass) is None:
                self._pedal.hold(held)
                raise GuitarToneError("Rocksmith didn't answer: needs its rs-keylights mod")
            self.on, self.owed, self.held = True, False, held
            self.slot = slot if slot != SILENT else None
            self._keep()
            self._pedal.silence()

    def pedal(self, slot: int | None = None, wait: float = 0.0, fallback: int | None = None) -> None:
        """The pedal's tone: on a preset (after wait, as Pedal.switch), or (None) the one it was on, or the song's
        tone's if the listener held one back meanwhile (fallback: neither known). The game not there: its volumes put
        at 0 once it is (look)."""
        with self._lock:
            if not self.on:
                return
            said = self._riff_loop.status()
            if said is not None and said.guitar is not None:
                self._seen(said.guitar)
            self.owed = self._riff_loop.guitar(0, 0) is None
            target = slot or self.slot or fallback
            self.on = False
            self._keep()
            if not self.held:  # (let go: what it held back comes first, a preset asked for after it)
                self._pedal.hold(False)
                wait = max(wait, RELEASED)
            if target is not None:
                self._pedal.switch(target, wait, insist=slot is not None)

    def hold(self, on: bool) -> None:
        """On Rocksmith's tone: whether the pedal's tone is held once it's back."""
        with self._lock:
            self.held = on
            self._keep()

    def look(self, said: GameLoop | None) -> None:
        """The game as its mod says it is: its volumes put at 0, if that's owed."""
        if self.owed and said is not None and said.guitar is not None:
            with self._lock:
                if self.owed and not self.on:
                    self._seen(said.guitar)
                    self.owed = self._riff_loop.guitar(0, 0) is None
                    self._keep()

    def info(self, said: GameLoop | None) -> dict[str, Any]:
        return {"game": self.on, "game_there": said is not None and said.guitar is not None}
