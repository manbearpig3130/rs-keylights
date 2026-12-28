from __future__ import annotations

import os
import tempfile
import threading
import time
import wave
from collections import deque
from contextlib import contextmanager
from importlib.resources import files
from pathlib import Path
from typing import Any, Callable, Iterator

from . import homes
from .library import ArrangementRef

# BS-RoFormer SW, the better of the two separators of a song's parts (stems): jarredou's 6-stem checkpoint
# (BS-Rofo-SW-Fixed), as jonkubis' Core ML port has it, on the Mac's GPU (the Neural Engine can't run it). Set up by
# tools/roformer-setup.sh in ~/Library/Application Support/rs-keylights/roformer: the model (compiled for this Mac
# too), and a Python with coremltools and scipy to run it (roformer_worker.py). A little longer than the song itself
# to split one, at the background priority it runs at (out of the game's and the keyboard's way): on an M1 MacBook
# Air, 1.1 times the song's length (8 minutes for Ghost of Perdition's 10:40 at the usual priority).
#
# On Linux, the split server's own (tools/rs-keylights-split-server.py --split: PyTorch, ZFTurbo's demix, the same
# checkpoint, on an NVIDIA GPU if there's one, else the CPU), set up by tools/linux-setup.sh in the server's own folder
# (~/.local/share/rs-keylights-split: shared with a server run on the same PC), one song at a time, at the idle
# priority. With DrumSep and RMVPE there (the server's setup fetches them), the kit's pieces and the vocals' melody
# too, as a split server's.

MODEL = "bs_roformer_6stem.mlpackage"
COMPILED = "bs_roformer_6stem.mlmodelc"  # (compiled once by the setup: else at each start, a while)
CHECKPOINT = "BS-Rofo-SW-Fixed.ckpt"  # (the split server's, on Linux)
KIT_CHECKPOINT = "aufr33-jarredou_DrumSep_model_mdx23c_ep_141_sdr_10.8059.ckpt"  # (its DrumSep)
MELODY_CHECKPOINT = "rmvpe.pt"  # (its RMVPE)
SETUP = "linux-setup.sh" if homes.LINUX else "roformer-setup.sh"


def tools_dir() -> Path:
    """Where it's set up (roformer-setup.sh puts it there; on Linux, the split server's own folder)."""
    if homes.LINUX:
        return Path(os.environ.get("RS_KEYLIGHTS_ROFORMER_TOOLS") or os.environ.get("RS_KEYLIGHTS_SPLIT_DATA") or
                    Path.home() / ".local" / "share" / "rs-keylights-split")
    return Path(os.environ.get("RS_KEYLIGHTS_ROFORMER_TOOLS",
                               Path.home() / "Library" / "Application Support" / "rs-keylights" / "roformer"))


def script() -> Path:
    """The split server (Linux splits with its --split): RS_KEYLIGHTS_SPLIT_SERVER, else this checkout's."""
    return Path(os.environ.get("RS_KEYLIGHTS_SPLIT_SERVER") or
                Path(__file__).resolve().parents[2] / "tools" / "rs-keylights-split-server.py")


class SplitLog:
    """What splitting on this computer's printed (its last KEPT lines, numbered from 1), and the song being split now
    and how far: as a split server's log (splitserver.log), for the page's view of it."""

    KEPT = 300

    def __init__(self) -> None:
        self._lines: deque[tuple[int, str, str]] = deque(maxlen=self.KEPT)
        self._count = 0
        self._working: dict[str, Any] | None = None
        self._lock = threading.Lock()

    def add(self, text: str) -> None:
        with self._lock:
            self._count += 1
            self._lines.append((self._count, time.strftime("%H:%M:%S"), text))

    def progress(self, song: str | None, done: float = 0.0) -> None:
        with self._lock:
            self._working = {"job": song, "progress": round(done, 3)} if song else None

    def since(self, n: int) -> dict[str, Any]:
        with self._lock:
            return {"lines": [list(line) for line in self._lines if line[0] > n], "next": self._count,
                    "working": dict(self._working) if self._working else None}


LOG = SplitLog()


def ready(tools: Path | None = None) -> bool:
    """Whether it's set up (roformer-setup.sh run): its model and the Python that runs it. On Linux, the split
    server's setup (its Python, the checkpoint) and the server itself."""
    tools = tools or tools_dir()
    if homes.LINUX:
        return all(p.exists() for p in (tools / "venv" / "ready.json", tools / "venv" / "bin" / "python",
                                         tools / "model" / CHECKPOINT, script()))
    return (tools / MODEL).is_dir() and (tools / "venv" / "bin" / "python").exists()


def make(ref: ArrangementRef, game_dir: Path, tools: Path | None = None, cache: Path | None = None,
         progress: Callable[[float], None] = lambda _done: None, server: dict[str, str] | None = None,
         kit_out: Path | None = None, melody: bool = False) -> list[str]:
    """A song's parts made by BS-RoFormer SW and kept (stems.store), how far along going to progress (0 to 1): its
    audio decoded (drums-setup.sh's decoder), separated by roformer_worker.py in the setup's own Python here (on
    Linux, the split server's --split, in its own), or by a split server ({"url", "key"}: splitserver), if one's
    given. One that doesn't answer: here instead, if it's set up
    here. With kit_out, a server that has DrumSep splits its drums into the kit's pieces too (stems.KIT), as 16-bit
    WAVs there (for the drum part: drums.make's pieces); with melody too, the vocals' melody (melody.json, there:
    the server's RMVPE). What's made besides the parts (none: not by this server, or here)."""
    import numpy as np

    from . import drums, partfile, splitserver, stems
    tools = tools or tools_dir()
    here = ready(tools)
    if server is None and not here:
        raise stems.StemsError(f"BS-RoFormer SW isn't set up: run tools/{SETUP}")
    with tempfile.TemporaryDirectory(prefix="rs-keylights-roformer-") as work_dir:
        work = Path(work_dir)
        try:
            drums.decode(ref, game_dir, work / "song.wav")
        except drums.DrumsError as exc:
            raise stems.StemsError(str(exc)) from exc
        with wave.open(str(work / "song.wav")) as w:
            rate, channels, frames = w.getframerate(), w.getnchannels(), w.getnframes()
        out = work / "parts"
        out.mkdir()
        made: dict[str, Path] | None = None
        pieces: list[str] = []
        if server is not None:
            try:
                if kit_out is not None and splitserver.has_kit(server["url"], server["key"]):
                    pieces = list(stems.KIT)
                if kit_out is not None and melody and splitserver.has_melody(server["url"], server["key"]):
                    pieces.append("melody")
                made = splitserver.split(server["url"], server["key"], work / "song.wav", [*stems.SEPARATED, *pieces],
                                         out, lambda done: progress(stems.SEPARATING * done))
            except splitserver.Unreachable as exc:
                if not here:
                    raise stems.StemsError(f"The split server at {server['url']} didn't answer ({exc})") from exc
            except splitserver.SplitServerError as exc:
                raise stems.StemsError(f"The split server couldn't split it: {exc}") from exc
        if made is None and homes.LINUX:  # (here, as the split server splits: its FLACs, as a server's)
            pieces = list(stems.KIT) if kit_out is not None and (tools / "model" / KIT_CHECKPOINT).exists() else []
            if kit_out is not None and melody and (tools / "model" / MELODY_CHECKPOINT).exists():
                pieces.append("melody")
            with _logged(ref, progress) as logged:
                made = _split_here(tools, work / "song.wav", out, [*stems.SEPARATED, *pieces], logged)
        wavs = {}
        if made is not None:  # (its FLACs, each read back as it was made; the kit's pieces to kit_out)
            if "melody" in made and kit_out is not None:
                made.pop("melody").replace(kit_out / "melody.json")
            for stem, flac in made.items():
                wavs[stem] = (kit_out if stem in pieces and kit_out is not None else work) / f"{stem}.wav"
                partfile.to_wav(flac, wavs[stem], f"Reading the split server's {stem}")
                flac.unlink()
                with wave.open(str(wavs[stem])) as w:
                    if (w.getnframes(), w.getnchannels(), w.getframerate()) != (frames, channels, rate):
                        raise stems.StemsError(f"The split server's {stem} isn't the song's length")
        else:
            model = tools / COMPILED if (tools / COMPILED).is_dir() else tools / MODEL
            worker = files("rs_keylights").joinpath("roformer_worker.py")

            with _logged(ref, progress) as logged:
                def along(_took: float) -> None:
                    try:
                        k, n = (int(v) for v in (out / "progress").read_text().split())
                    except (OSError, ValueError):
                        return
                    logged(stems.SEPARATING * k / max(n, 1))

                stems._run([str(tools / "venv" / "bin" / "python"), "-I", str(worker), str(model), str(work / "song.wav"),
                            str(out), *stems.SEPARATED], dict(os.environ), "Separating it with BS-RoFormer SW",
                            along, LOG.add)
            for stem in stems.SEPARATED:
                raw = out / f"{stem}.raw"
                part = np.fromfile(raw, dtype=np.int16)
                if part.size != frames * channels:
                    raise stems.StemsError(f"BS-RoFormer SW's {stem} didn't finish")
                wavs[stem] = work / f"{stem}.wav"
                stems._write_wav(wavs[stem], part.reshape(-1, channels), rate)
                raw.unlink()
                del part
        (work / "song.wav").unlink()
        stems.store(ref, {stem: wav for stem, wav in wavs.items() if stem not in pieces}, rate, stems.ROFORMER, cache,
                    progress, stems.SEPARATING)
    return pieces if made is not None else []


@contextmanager
def _logged(ref: ArrangementRef, progress: Callable[[float], None]) -> Iterator[Callable[[float], None]]:
    """A song split on this computer, in LOG: its name, how far (the progress given, passed on), and its end."""
    from . import stems
    song = ref.title  # ("Artist - Song")

    def far(done: float) -> None:
        LOG.progress(song, min(done / stems.SEPARATING, 1.0))  # (the rest: keeping its parts)
        progress(done)

    LOG.add(f"{song}: splitting it on this computer")
    LOG.progress(song)
    try:
        yield far
    except Exception as exc:
        LOG.add(f"{song}: not split: {(str(exc).splitlines() or [type(exc).__name__])[0]}")
        raise
    finally:
        LOG.progress(None)


def _split_here(tools: Path, song: Path, out: Path, parts: list[str],
                progress: Callable[[float], None]) -> dict[str, Path]:
    """A song split on Linux by the split server's --split, in its own Python (at the idle priority: stems._run), as
    it splits one sent: each part's FLAC (melody.json for the melody), by name."""
    from . import stems

    def along(_took: float) -> None:
        try:
            done = float((out / "progress").read_text())
        except (OSError, ValueError):
            return
        progress(stems.SEPARATING * min(max(done, 0.0), 1.0))

    stems._run([str(tools / "venv" / "bin" / "python"), "-I", str(script()), "--serve", "--data", str(tools),
                "--device", "auto", "--split", str(song), "--out", str(out), "--parts", ",".join(parts)],
               dict(os.environ), "Separating it with BS-RoFormer SW", along, LOG.add)
    made = {part: out / (f"{part}.json" if part == "melody" else f"{part}.flac") for part in parts}
    missing = [part for part, path in made.items() if not path.exists()]
    if missing:
        raise stems.StemsError(f"BS-RoFormer SW didn't make the {', '.join(missing)}")
    return made
