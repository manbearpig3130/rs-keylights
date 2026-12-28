from __future__ import annotations

import importlib.util
import os
import re
import subprocess
import sys
import threading
import time
from pathlib import Path
from typing import Callable, Iterable

from . import pedal, pedaltones
from .tonemessages import SOURCE

# The two programs that switch the guitar's pedal with the song's tones, run by the page while it's open, if it's asked
# to: `rs-keylights song-tones` (the tones as Rocksmith plays them, on a MIDI source) and `dnafx-preset listen` (the
# pedal's presets for them). RS Re-ARMed's sidekicks mod can start them with the game too, from its sidekicks.conf, and
# they can be started by hand: one that runs already, whoever started it, isn't started again, and one started here
# stops as soon as another is seen.

LOOK = 2.0  # seconds between looks at what runs
AGAIN = 30.0  # seconds before one that ended by itself is started again
QUIT = 3.0  # seconds one gets to stop, asked to
TONES, LISTENER = "song-tones", "dnafx-preset"
_WORD = r"(?=\s|$)"
_TONES = re.compile(r"(?:^|[/\s])rs[-_]keylights(?:\.cli)?\s(?:.*\s)?song-tones" + _WORD)
_LISTENER = re.compile(r"(?:^|[/\s])dnafx[-_]preset\s(?:.*\s)?listen" + _WORD)
_SOURCE = re.compile(r"--midi-source[=\s]+[\"']?" + SOURCE)

# Each runs under a small shell that waits on a pipe this process holds open: however this one ends, killed too, the
# pipe closes and the shell stops it (its session is its own: SIGTERM to all of it, which song-tones cleans up at,
# then SIGKILL)
_KEEPER = f"""exec 3<&0
"$@" </dev/null 3<&- &
pid=$!
cat <&3 >/dev/null &
held=$!
exec 3<&-
while kill -0 $pid 2>/dev/null && kill -0 $held 2>/dev/null; do sleep 0.5; done
trap : TERM
kill -s TERM 0
n=0
while [ $n -lt {int(QUIT / 0.1)} ] && kill -0 $pid 2>/dev/null; do sleep 0.1; n=$((n + 1)); done
kill -0 $pid 2>/dev/null && kill -s KILL $pid
exit 0
"""


def processes() -> list[tuple[int, int, str]]:
    """What runs on this computer: (its number, its parent's, its command line)."""
    # (an -o each: on the Mac the text after "=" is the heading, commas too)
    found = subprocess.run(["ps", "-axww", "-o", "pid=", "-o", "ppid=", "-o", "command="], capture_output=True, text=True, timeout=5)
    rows = (line.split(None, 2) for line in found.stdout.splitlines())
    return [(int(row[0]), int(row[1]), row[2]) for row in rows if len(row) == 3]


def running_elsewhere(rows: Iterable[tuple[int, int, str]], ours: set[int]) -> set[str]:
    """Which of the two run, not started by the processes given (nor by theirs). A listener that follows another
    source (RS Companion's) has the pedal already, and wants no song tones of ours: both."""
    rows = list(rows)
    parents = {pid: parent for pid, parent, _ in rows}

    def of_ours(pid: int) -> bool:
        for _ in range(64):
            if pid in ours:
                return True
            if pid not in parents or pid <= 1:
                return False
            pid = parents[pid]
        return False

    found: set[str] = set()
    for pid, _, command in rows:
        if of_ours(pid):
            continue
        if _TONES.search(command):
            found.add(TONES)
        if _LISTENER.search(command):
            found |= {LISTENER} if _SOURCE.search(command) else {LISTENER, TONES}
    return found


def commands() -> dict[str, list[str]]:
    """The two, as they're run here: the listener with the tone map and program map it has in sidekicks.conf, if it's
    there (kept for once it's gone), so the pedal does as it did."""
    pedaltones.keep_listener()
    setup = pedaltones.listener_setup()
    listen = [sys.executable, "-m", "dnafx_preset", "listen", "--midi-source", SOURCE, "--hold-file", str(pedal.HOLD_FILE)]
    if setup.given or setup.tone_map.exists():
        listen += ["--config", str(setup.tone_map)]
    if setup.program_map:
        listen += ["--midi-program-map", ",".join(f"{p}={s}" for p, s in setup.program_map.items())]
    return {TONES: [sys.executable, "-m", "rs_keylights.cli", "song-tones"], LISTENER: listen}


def installed() -> bool:
    return importlib.util.find_spec("dnafx_preset") is not None


class _Program:
    def __init__(self, command: list[str], log: Path) -> None:
        log.parent.mkdir(parents=True, exist_ok=True)
        self.log = log
        with open(log, "wb") as fresh:  # (begun again: what it has is this run's)
            fresh.write(b"")
        with open(log, "ab") as out:
            self._child = subprocess.Popen(["/bin/sh", "-c", _KEEPER, "rs-keylights", *command], stdin=subprocess.PIPE,
                                           stdout=out, stderr=out, start_new_session=True)
        self.pid = self._child.pid

    @property
    def running(self) -> bool:
        return self._child.poll() is None

    def said(self) -> str:
        """Its last line."""
        try:
            lines = self.log.read_text(errors="replace").strip().splitlines()
        except OSError:
            return ""
        return lines[-1].removeprefix("Error: ") if lines else ""

    def stop(self) -> None:
        if self._child.stdin is not None:
            self._child.stdin.close()
        try:
            self._child.wait(QUIT + 2)
        except subprocess.TimeoutExpired:
            self._child.kill()
            self._child.wait()


class PedalPrograms:
    """The two, kept running while they're wanted (on), each unless it runs elsewhere."""

    def __init__(self, logs: Path | None = None, listing: Callable[[], list[tuple[int, int, str]]] | None = None,
                 made: Callable[[], dict[str, list[str]]] | None = None, there: Callable[[], bool] | None = None,
                 look: float = LOOK) -> None:
        self._logs, self._look = logs, look
        self._listing, self._made, self._there = listing or processes, made or commands, there or installed
        self._lock = threading.Lock()  # (what's below)
        self._turning = threading.Lock()  # (on or off, one at a time)
        self._ours: dict[str, _Program] = {}
        self._elsewhere: set[str] = set()
        self._failed: dict[str, tuple[float, str]] = {}  # (one that ended by itself: when, its last words)
        self._quit = threading.Event()
        self._thread: threading.Thread | None = None

    def set(self, on: bool) -> None:
        with self._turning:
            if on and self._thread is None:
                self._quit = threading.Event()
                self._thread = threading.Thread(target=self._run, args=(self._quit,), daemon=True)
                self._thread.start()
            elif not on and self._thread is not None:
                self._quit.set()
                self._thread.join()
                self._thread = None

    def info(self) -> dict[str, object]:
        """For the page: whether they're wanted, whether they can be (dnafx-preset is installed), and how it is."""
        there = self._there()
        with self._lock:
            on = self._thread is not None
            if not there:
                said = "Needs dnafx-preset"
            elif not on:
                said = ""
            elif self._elsewhere:
                said = "Started elsewhere already (sidekicks, say): " + " and ".join(sorted(self._elsewhere))
            elif self._failed:
                name, (_, why) = next(iter(self._failed.items()))
                said = f"{name} stopped: {why}" if why else f"{name} stopped"
            else:
                said = "Running" if len(self._ours) == 2 else "Starting"
        return {"on": on, "there": there, "said": said}

    def _run(self, quit_: threading.Event) -> None:
        try:
            while True:
                try:
                    self.step()
                except (OSError, ValueError, subprocess.SubprocessError) as exc:
                    with self._lock:
                        self._failed["Starting"] = (time.monotonic(), str(exc))
                if quit_.wait(self._look):
                    return
        finally:
            with self._lock:
                ours, self._ours = self._ours, {}
                self._elsewhere, self._failed = set(), {}
            for program in reversed(ours.values()):
                program.stop()

    def step(self) -> None:
        """One look: those running elsewhere stopped here, those not running started."""
        if not self._there():
            return
        with self._lock:
            ours = dict(self._ours)
        elsewhere = running_elsewhere(self._listing(), {os.getpid(), *(p.pid for p in ours.values())})
        now = time.monotonic()
        for name, program in ours.items():
            if name in elsewhere:
                program.stop()
            elif program.running:
                continue
            with self._lock:
                del self._ours[name]
                if name not in elsewhere:
                    self._failed[name] = (now, program.said())
        with self._lock:
            self._elsewhere = elsewhere
            self._failed.pop("Starting", None)
            for name in elsewhere:
                self._failed.pop(name, None)
            wanted = [n for n in (LISTENER, TONES) if n not in elsewhere and n not in self._ours
                      and now - self._failed.get(n, (-AGAIN, ""))[0] >= AGAIN]
        for name in wanted:
            program = _Program(self._made()[name], self._log(name))
            with self._lock:
                self._failed.pop(name, None)
                self._ours[name] = program

    def _log(self, name: str) -> Path:
        """Where its output goes: the listener's where sidekicks has it, as the page reads there which preset it
        switched to."""
        return pedal.SIDEKICK_LOG if name == LISTENER and self._logs is None else \
            (self._logs or pedal.SIDEKICK_LOG.parent) / f"sidekick-{name}.log"
