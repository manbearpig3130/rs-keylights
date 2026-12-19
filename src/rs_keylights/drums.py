from __future__ import annotations

import hashlib
import json
import os
import shutil
import struct
import subprocess
import tempfile
import time
import wave
from dataclasses import dataclass
from importlib.resources import files
from pathlib import Path
from typing import Any, Callable, Sequence

from . import homes
from .library import ArrangementRef
from .psarc import Archive, ArchiveError

# A song's drum part, transcribed from its own audio, kept to play along with its arrangements: the song's audio
# taken from its archive and decoded, its drums separated from the rest (Demucs, the model rearmed-mods' Song Stems
# runs on the Neural Engine), transcribed (ADTOF: kick, snare, tom, hi-hat, cymbal, a strength for each 100 times a
# second), then refined here (each hit's velocity from how loud it is; the toms as low, mid and high by their pitch;
# the cymbals as crash or ride by their pattern; the hi-hats closed: open ones can't be told from the cymbals' wash
# in the drum track) and snapped to
# the chart's 16th notes, so it keeps time with the game's song (Riff Repeater and speed changes too). With the kit's
# pieces (DrumSep's kick, snare, toms, hi-hat, ride and crash, from BS-RoFormer SW's drums, on a split server), the
# refining's from their own sound instead (refine_kit, as Riley and Dixon's ADTOF+DrumSep does it): crash or ride by
# which of the two rises more as it's struck, a hi-hat open where it rings on, each hit's velocity from its own
# piece.

DRUMS_VERSION = 2  # (of the kept parts: another, made again; 2: hits no longer pulled onto the chart's beats)
KICK, SNARE, CLOSED_HAT, OPEN_HAT, CRASH, RIDE = 36, 38, 42, 46, 49, 51  # General MIDI drums
TOMS = (43, 47, 50)  # low (high floor tom), mid (low-mid tom), high
NAMES = {KICK: "kick", SNARE: "snare", CLOSED_HAT: "hi-hat", OPEN_HAT: "open hi-hat", CRASH: "crash", RIDE: "ride",
         43: "low tom", 47: "mid tom", 50: "high tom"}
FPS = 100  # the model's strengths a second
CLASSES = ("kick", "snare", "tom", "hi-hat", "cymbal")  # (its columns)
ADTOF_THRESHOLDS = (0.22, 0.24, 0.32, 0.22, 0.30)  # a hit rises this much at least (ADTOF's own)
THRESHOLDS = (0.22, 0.16, 0.32, 0.22, 0.30)  # (the snare's lower: a few quiet ones missed)
AVERAGE = 0.1  # seconds: a hit rises over its drum's strength on average over this before it (as ADTOF's)
COMBINE = 0.02  # seconds: one drum's peaks this close, one hit
SNAP_MOST = 0.012  # seconds a hit's moved to the chart's grid at most (about the model's own precision: further,
# left where the record has it)
DRUM_CHANNEL = 10  # General MIDI's drums
ALIGN_MOST = 0.08  # seconds a song's drum part is moved at most, onto its chart (align)...
ALIGN_LEAST = 40  # ...from this many kicks and snares near its 16ths at least (fewer: as it is)
CLUSTER = 0.012  # seconds: the kicks' and snares' offsets this close together, one cluster (align)


@dataclass(frozen=True)
class Hit:
    time: float  # seconds into the song
    note: int  # General MIDI drum note
    velocity: int


def tools_dir() -> Path:
    """Where the tools that make drum parts are (drums-setup.sh puts them there)."""
    return Path(os.environ.get("RS_KEYLIGHTS_DRUMS_TOOLS",
                               Path.home() / "Library" / "Application Support" / "rs-keylights" / "drums"))


def cache_dir() -> Path:
    return Path.home() / "Library" / "Caches" / "rs-keylights" / "drums"


def helper(tools: Path | None = None) -> Path:
    """The decoder (and on the Mac the separator): drums-setup.sh's rs-stems-drums (on Linux, linux-setup.sh's); on
    Linux without it, the Linux edition's Song Stems helper as rearmed-mods installs it (its home's stems/rs-stems),
    which decodes the game's audio as the game does too."""
    own = (tools or tools_dir()) / "rs-stems-drums"
    if own.exists() or not homes.LINUX:
        return own
    installed = homes.rearmed_home() / "stems" / "rs-stems"
    return installed if installed.exists() else own


def song_stems_home() -> Path:
    """Song Stems' folder (rearmed-mods'): its model, Demucs'."""
    return homes.rearmed_home() / "stems"


def _cache_file(ref: ArrangementRef, cache: Path | None = None) -> Path:
    return (cache or cache_dir()) / f"{Path(ref.archive).name}#{ref.song_key}.json"


_read: dict[Path, tuple[float, int, int, list[Hit] | None, bool]] = {}  # (parts read: by file, as it was then: its
# time and size, the version read for, and whether it's aligned)


def kept(ref: ArrangementRef, cache: Path | None = None, beats: Sequence[float] | None = None) -> list[Hit] | None:
    """A song's drum part, made already; None if it hasn't one. (Read once, again only when its file changes: a
    remote asks often.) With the song's beats, one made before it was aligned to its chart is aligned, and kept so."""
    path = _cache_file(ref, cache)
    try:
        stat = path.stat()
    except OSError:
        return None
    seen = _read.get(path)
    if seen is not None and seen[:3] == (stat.st_mtime, stat.st_size, DRUMS_VERSION) and (seen[4] or not beats):
        return seen[3]
    try:
        data = json.loads(path.read_text())
    except (OSError, ValueError):
        return None
    hits, aligned = None, False
    if isinstance(data, dict) and data.get("version") == DRUMS_VERSION:
        hits, aligned = [Hit(float(t), int(n), int(v)) for t, n, v in data.get("hits", [])], bool(data.get("aligned"))
        if not aligned and beats:
            hits = align(hits, beats)
            keep(ref, hits, cache)
            return hits
    _read[path] = (stat.st_mtime, stat.st_size, DRUMS_VERSION, hits, aligned)
    return hits


def made_before(ref: ArrangementRef, cache: Path | None = None) -> bool:
    """Whether the song's drum part was made, by this version or an earlier one."""
    return _cache_file(ref, cache).exists()


def keep(ref: ArrangementRef, hits: Sequence[Hit], cache: Path | None = None) -> None:
    path = _cache_file(ref, cache)
    path.parent.mkdir(parents=True, exist_ok=True)
    temp = path.with_suffix(".tmp")
    temp.write_text(json.dumps({"version": DRUMS_VERSION, "song": ref.title, "aligned": True,
                                "hits": [[round(h.time, 4), h.note, h.velocity] for h in hits]}))
    temp.replace(path)


# Hits from the model's strengths

def pick(strengths: Any, thresholds: Sequence[float] = THRESHOLDS) -> list[tuple[float, int, float]]:
    """Each drum's hits in the model's strengths (frames x CLASSES), as ADTOF picks them (madmom's note peak picking):
    where its strength rises over its average (from AVERAGE before to a frame after) by its threshold at least, the
    highest of the frames around it (2 before, 1 after), peaks within COMBINE of each other taken as one (the
    highest). (seconds, class, how far it rises), in time."""
    import numpy as np
    act = np.asarray(strengths, dtype=np.float32)
    before, after = round(AVERAGE * FPS), 1
    out: list[tuple[float, int, float]] = []
    for c in range(act.shape[1]):
        x = act[:, c]
        padded = np.pad(x, (before, after), mode="edge")
        average = np.convolve(padded, np.ones(before + 1 + after) / (before + 1 + after), mode="valid")
        rise = np.maximum(0.0, x - average)
        around = np.pad(rise, (2, 1), mode="edge")
        highest = np.max(np.stack([around[k:k + len(rise)] for k in range(4)]), axis=0)
        peaks = np.flatnonzero((rise >= highest) & (rise >= thresholds[c]))
        group: list[int] = []
        for i in [*peaks.tolist(), None]:
            if i is not None and group and i - group[-1] <= COMBINE * FPS:
                group.append(i)
                continue
            if group:
                best = max(group, key=lambda k: rise[k])
                out.append((best / FPS, c, float(rise[best])))
            group = [i] if i is not None else []
    return sorted(out)


KIT_HOP = 0.005  # seconds: a kit piece's loudness, its RMS in each this long (its envelope)
OPEN_HOLDS = 0.75  # a hi-hat is open if its piece stays this loud (of its peak) after it's struck...
OPEN_OVER = 0.15  # ...for this long, or till the next hi-hat (Riley and Dixon's)
OPEN_LEAST = 0.03  # seconds to the next hi-hat at least, to tell (closer: closed)


def envelope(wav: Path, hop: float = KIT_HOP) -> tuple[Any, float]:
    """A WAV's loudness: its RMS (both channels, of 1) in each hop, read a piece at a time; and the hop, as it is."""
    import numpy as np
    with wave.open(str(wav)) as w:
        rate, channels = w.getframerate(), w.getnchannels()
        step = max(round(rate * hop), 1)
        out = []
        while True:
            data = w.readframes(step * 8192)
            if not data:
                break
            x = np.frombuffer(data, dtype=np.int16).astype(np.float32) / 32768.0
            x = x[:len(x) // channels * channels].reshape(-1, channels)
            n = -(-len(x) // step) * step
            x = np.pad(x, ((0, n - len(x)), (0, 0)))
            out.append(np.sqrt((x.reshape(-1, step, channels) ** 2).mean(axis=(1, 2))))
    return (np.concatenate(out) if out else np.zeros(0, dtype=np.float32)), step / rate


def _span(env: Any, hop: float, start: float, end: float) -> Any:
    lo, hi = max(int(start / hop), 0), max(int(end / hop) + 1, 0)
    return env[lo:min(hi, len(env))]


def _peak(env: Any, hop: float, t: float) -> float:
    """A piece's loudest as it's struck at t (10 ms before to 40 ms after)."""
    got = _span(env, hop, t - 0.01, t + 0.04)
    return float(got.max()) if len(got) else 0.0


def _rise(env: Any, hop: float, t: float) -> float:
    """How much a piece rises as it's struck at t: its loudest then over its average just before (80 to 20 ms)."""
    before = _span(env, hop, t - 0.08, t - 0.02)
    return _peak(env, hop, t) - (float(before.mean()) if len(before) else 0.0)


def _open(env: Any, hop: float, t: float, until: float) -> bool:
    """A hi-hat struck at t open: its piece stays OPEN_HOLDS of its peak from 10 ms after the peak until the next
    hi-hat (until) or OPEN_OVER, whichever's first."""
    import numpy as np
    lo = max(int((t - 0.01) / hop), 0)
    near = env[lo:max(int((t + 0.04) / hop) + 1, lo + 1)]
    if not len(near) or near.max() <= 0:
        return False
    top = lo + int(np.argmax(near))
    end = min(t + OPEN_OVER, until - 0.01)
    if end - top * hop < OPEN_LEAST:
        return False
    after = env[top + 2:int(end / hop) + 1]
    return bool(len(after)) and float(after.min()) >= OPEN_HOLDS * float(env[top])


def refine_kit(picked: Sequence[tuple[float, int, float]], audio: Any, rate: int,
               envelopes: dict[str, tuple[Any, float]], toms: Any = None) -> list[Hit]:
    """The picked hits as General MIDI drums, refined from the kit's pieces (envelopes: each piece's, by stems.KIT's
    names, and its hop; toms: the toms' piece, mono samples, for their pitch): the cymbals crash or ride by which of
    the two rises more as it's struck (the louder one: a crash still ringing doesn't make the ride's hit a crash), the
    hi-hats open where theirs rings on (_open), and each hit's velocity from its own piece (against that piece's
    loudest). Whatever has no piece: as refine has it, from the drum track."""
    import numpy as np
    base = refine(picked, audio, rate)
    notes = [h.note for h in base]
    if toms is not None:  # (their pitch from their own sound)
        at = [i for i, (_t, c, _s) in enumerate(picked) if c == 2]
        for i, hit in zip(at, refine([picked[i] for i in at], toms, rate)):
            notes[i] = hit.note
    hats = [t for t, c, _s in picked if c == 3]
    pieces: list[str | None] = []
    for i, (t, c, _s) in enumerate(picked):
        piece: str | None = {0: "kick", 1: "snare", 2: "toms", 3: "hh"}.get(c)
        if c == 3 and "hh" in envelopes:
            env, hop = envelopes["hh"]
            later = hats[min(int(np.searchsorted(hats, t, side="right")), len(hats) - 1)]
            notes[i] = OPEN_HAT if _open(env, hop, t, later if later > t else t + 10.0) else CLOSED_HAT
        elif c == 4 and "ride" in envelopes and "crash" in envelopes:
            ride, crash = _rise(*envelopes["ride"], t), _rise(*envelopes["crash"], t)
            piece = "ride" if ride > crash else "crash"
            notes[i] = RIDE if piece == "ride" else CRASH
        elif c == 4:
            piece = "ride" if notes[i] == RIDE else "crash"
        pieces.append(piece if piece in envelopes else None)
    loud = [_peak(*envelopes[piece], t) if piece is not None else 0.0 for (t, _c, _s), piece in zip(picked, pieces)]
    velocity = [h.velocity for h in base]
    for piece in {p for p in pieces if p is not None}:
        members = [i for i, p in enumerate(pieces) if p == piece]
        top = float(np.percentile([loud[i] for i in members], 95)) or 1.0
        for i in members:
            velocity[i] = int(np.clip(round(127 * (loud[i] / top) ** 0.6), 30, 127))
    return [Hit(h.time, note, v) for h, note, v in zip(base, notes, velocity)]


# Refined from the drum track: velocities, which tom, crash or ride, open or closed hi-hat

def refine(picked: Sequence[tuple[float, int, float]], audio: Any, rate: int) -> list[Hit]:
    """The picked hits as General MIDI drums, from the drum track (mono samples, -1 to 1): each one's velocity from
    how loud its drum's band is as it's struck (against that drum's loudest), the toms in up to 3 pitches (by their
    low resonance), the cymbals crash or ride (a ride's hits come in steady runs), and the hi-hats open where they
    ring on: there's no telling them from the cymbals' wash in the drum track, so they're all closed)."""
    import numpy as np
    x = np.asarray(audio, dtype=np.float32)
    window = 2048
    spectrum = np.fft.rfftfreq(window, 1 / rate)

    def frame(t: float, after: float = 0.0) -> Any:
        start = max(int((t + after) * rate) - window // 4, 0)
        seg = x[start:start + window]
        if len(seg) < window:
            seg = np.pad(seg, (0, window - len(seg)))
        return np.abs(np.fft.rfft(seg * np.hanning(window)))

    def band(mag: Any, lo: float, hi: float) -> float:
        sel = (spectrum >= lo) & (spectrum < hi)
        return float(np.sqrt(np.mean(mag[sel] ** 2))) if sel.any() else 0.0

    BANDS = {0: (40, 120), 1: (150, 5000), 2: (70, 400), 3: (6000, 14000), 4: (4000, 12000)}
    loudness = [band(frame(t), *BANDS[c]) for t, c, _s in picked]
    out: list[Hit] = []
    by_class: dict[int, list[int]] = {}
    for i, (_t, c, _s) in enumerate(picked):
        by_class.setdefault(c, []).append(i)
    velocity = [100] * len(picked)
    for c, members in by_class.items():
        top = float(np.percentile([loudness[i] for i in members], 95)) or 1.0
        for i in members:
            velocity[i] = int(np.clip(round(127 * (loudness[i] / top) ** 0.6), 30, 127))
    # Toms: their pitch, the strongest peak of 60-400 Hz just after the stroke; up to 3 groups
    tom_note: dict[int, int] = {}
    toms = by_class.get(2, [])
    if toms:
        sel = (spectrum >= 60) & (spectrum < 400)
        pitch = np.array([spectrum[sel][int(np.argmax(frame(picked[i][0], 0.02)[sel]))] for i in toms])
        logs = np.log(pitch)
        spread = float(np.percentile(logs, 90) - np.percentile(logs, 10))
        groups = 3 if spread > np.log(1.5) else 2 if spread > np.log(1.2) else 1
        edges = np.percentile(logs, np.linspace(0, 100, groups + 1)[1:-1]) if groups > 1 else np.array([])
        notes = TOMS if groups == 3 else (TOMS[0], TOMS[2]) if groups == 2 else (TOMS[1],)
        for i, lg in zip(toms, logs):
            tom_note[i] = notes[int(np.searchsorted(edges, lg))]
    # Cymbals: a ride's hits are a steady run (at least 4, each within 0.6 s of the next); the rest crash
    ride: set[int] = set()
    cymbals = by_class.get(4, [])
    run: list[int] = []
    for i in cymbals + [-1]:
        if i >= 0 and run and picked[i][0] - picked[run[-1]][0] <= 0.6:
            run.append(i)
            continue
        if len(run) >= 4:
            ride.update(run)
        run = [i] if i >= 0 else []
    for i, (t, c, _s) in enumerate(picked):
        note = (KICK if c == 0 else SNARE if c == 1 else tom_note.get(i, TOMS[1]) if c == 2 else
                CLOSED_HAT if c == 3 else RIDE if i in ride else CRASH)
        out.append(Hit(t, note, velocity[i]))
    return out


def _sixteenths(beats: Sequence[float]) -> Any:
    """The chart's 16th notes (between its beats), in time; none without two beats."""
    import numpy as np
    b = np.array(sorted(beats), dtype=np.float64)
    if len(b) < 2:
        return np.array([])
    return np.concatenate([np.linspace(b0, b1, 5)[:-1] for b0, b1 in zip(b, b[1:])] + [b[-1:]])


def _nearest(grid: Any, t: Any) -> Any:
    import numpy as np
    i = np.clip(np.searchsorted(grid, t), 1, len(grid) - 1)
    return np.where(np.abs(grid[i] - t) < np.abs(grid[i - 1] - t), grid[i], grid[i - 1])


def align(hits: Sequence[Hit], beats: Sequence[float]) -> list[Hit]:
    """The hits moved onto the chart, then snapped: a song's chart can be tens of milliseconds off its audio (custom
    ones especially), and the parts play by the chart, so the drums, made from the audio, are moved by as much as
    its kicks and snares are off the chart's 16ths: where most of them are (the median of the densest CLUSTER of
    their offsets, within half a 16th and ALIGN_MOST; from ALIGN_LEAST of them at least)."""
    import numpy as np
    grid = _sixteenths(beats)
    if not len(grid) or not hits:
        return list(hits)
    t = np.array([h.time for h in hits if h.note in (KICK, SNARE)])
    off = t - _nearest(grid, t) if len(t) else np.array([])
    step = float(np.median(np.diff(grid)))
    near = np.sort(off[np.abs(off) <= min(ALIGN_MOST, 0.5 * step)])
    shift = 0.0
    if len(near) >= ALIGN_LEAST:
        counts = np.searchsorted(near, near + CLUSTER) - np.arange(len(near))  # (each one's, and those just after it)
        first = int(np.argmax(counts))
        shift = float(np.median(near[first:first + counts[first]]))
    return snap([Hit(round(h.time - shift, 4), h.note, h.velocity) for h in hits], beats)


def snap(hits: Sequence[Hit], beats: Sequence[float]) -> list[Hit]:
    """The hits as the record has them, tidied: one within SNAP_MOST of the chart's 16th notes (between its beats)
    put on it, the rest left where they are, and one drum twice on a time once (the louder). (A chart off its
    audio: align moves them first.)"""
    import numpy as np
    grid = _sixteenths(beats)
    if not len(grid) or not hits:
        return list(hits)
    t = np.array([h.time for h in hits])
    at = _nearest(grid, t)
    kept_hits: dict[tuple[float, int], Hit] = {}
    for h, m, g in zip(hits, t, at):
        when = float(g) if abs(g - m) <= SNAP_MOST else float(m)
        key = (round(when, 4), h.note)
        if key not in kept_hits or kept_hits[key].velocity < h.velocity:
            kept_hits[key] = Hit(round(when, 4), h.note, h.velocity)
    return sorted(kept_hits.values(), key=lambda h: (h.time, h.note))


# Making one: the tools

# The game's Vorbis codebooks (for decoding its audio), from its x86-64 image: a table of pointers into one block
# (rearmed-mods' Song Stems writes the same file from inside the game). For the one image these addresses are of.
IMAGE_SHA256 = "3716171942ad3b920853a6e7c330d839d2cacd876058989ece5dfa9f466a3c9d"
CODEBOOK_TABLE, CODEBOOK_COUNT, CODEBOOK_SLACK, IMAGE_BASE = 0x1018ad3c0, 599, 0x400, 0x100000000


class DrumsError(Exception):
    pass


def codebooks(game_dir: Path, out: Path) -> None:
    """The codebook library (codebooks.bin: "RSCB", the count, each one's offset, the data) from the game's image
    (RS Re-ARMed's: on Linux, its image/ beside the game folder). On Linux without it, Song Stems' own copy (it
    writes the same file from inside the game)."""
    out.parent.mkdir(parents=True, exist_ok=True)
    images = homes.game_image(game_dir)
    image = next((i for i in images if i.exists()), images[0])
    try:
        data = image.read_bytes()
    except OSError as exc:
        own = Path(os.environ.get("XDG_CACHE_HOME") or Path.home() / ".cache") / "rs-rearmed" / "stems" / "codebooks.bin"
        try:
            if homes.LINUX and own.read_bytes()[:4] == b"RSCB":
                shutil.copyfile(own, out)
                return
        except OSError:
            pass
        raise DrumsError(f"Can't read the game's image ({image}): {exc}") from exc
    if hashlib.sha256(data).hexdigest() != IMAGE_SHA256:
        raise DrumsError("The game's image isn't the one known (another Rocksmith build): no codebooks")
    pointers = struct.unpack_from(f"<{CODEBOOK_COUNT}Q", data, CODEBOOK_TABLE - IMAGE_BASE)
    offsets = [p - pointers[0] for p in pointers]
    if any(b < a for a, b in zip(offsets, offsets[1:])) or offsets[-1] >= 1 << 20:
        raise DrumsError("The game's codebook table doesn't look right")
    block = data[pointers[0] - IMAGE_BASE:pointers[0] - IMAGE_BASE + offsets[-1] + CODEBOOK_SLACK]
    out.write_bytes(b"RSCB" + struct.pack(f"<I{CODEBOOK_COUNT}I", CODEBOOK_COUNT, *offsets) + block)


def _song_bank(ref: ArrangementRef) -> str:
    """The name of a song's sound bank, as its manifest has it (SongBank: song_painkiller.bnk), else as they're named."""
    try:
        with Archive(Path(ref.archive)) as archive:
            for name in archive.names:
                if not (name.startswith("manifests/") and name.endswith(".json")):
                    continue
                try:
                    manifest = json.loads(archive.read(name))
                except ValueError:
                    continue
                for entry in ((manifest.get("Entries") if isinstance(manifest, dict) else None) or {}).values():
                    attributes = entry.get("Attributes") if isinstance(entry, dict) else None
                    if isinstance(attributes, dict) and attributes.get("SongKey") == ref.song_key and \
                            attributes.get("SongBank"):
                        return str(attributes["SongBank"])
    except OSError:
        pass
    return f"song_{ref.song_key.lower()}.bnk"


def song_audio(ref: ArrangementRef, game_dir: Path) -> bytes:
    """A song's audio (its Wwise .wem): the one its sound bank names, from the archive with that bank (its own, else
    songs.psarc: on-disc songs and Rocksmith 1's, whose charts are in a pack of their own, else any other); an archive
    with just one song's audio and no bank, its longer (the other is its preview)."""
    return song_audio_file(ref, game_dir)[1]


def song_audio_file(ref: ArrangementRef, game_dir: Path) -> tuple[int | None, bytes]:
    """A song's audio (song_audio) and its file ID: the .wem's name, the number Wwise streams it by (None: not a
    number)."""
    import struct
    bank = f"audio/mac/{_song_bank(ref)}".lower()
    own = Path(ref.archive)
    others = sorted(p for p in [*game_dir.glob("*.psarc"), *(game_dir / "dlc").glob("*.psarc")]
                    if p not in (own, game_dir / "songs.psarc"))
    for path in [own, game_dir / "songs.psarc", *others]:
        try:
            with Archive(path) as archive:
                names = {name.lower(): name for name in archive.names}
                if bank not in names:
                    continue
                data = archive.read(names[bank])
                wems = {int(Path(name).stem): name for name in archive.names
                        if name.lower().endswith(".wem") and Path(name).stem.isdigit()}
                named = {struct.unpack_from("<I", data, i)[0] for i in range(len(data) - 3)} & wems.keys()
                if named:
                    return max(((i, archive.read(wems[i])) for i in named), key=lambda got: len(got[1]))
        except (OSError, ArchiveError):
            continue
    with Archive(own) as archive:  # (no bank found: its own audio, if it's just one song's: one bank at most)
        wems = [name for name in archive.names if name.lower().endswith(".wem")]
        banks = [name for name in archive.names if name.lower().endswith(".bnk") and "preview" not in name.lower()]
        if 0 < len(wems) <= 2 and len(banks) <= 1:
            longest = max(((name, archive.read(name)) for name in wems), key=lambda got: len(got[1]))
            stem = Path(longest[0]).stem
            return (int(stem) if stem.isdigit() else None), longest[1]
    raise DrumsError(f"No audio found for this song (its sound bank, {_song_bank(ref)}, isn't in the game's files)")


# How far along making a part is (0 to 1): each step's share. Separating says how far it is (the frames it's done);
# transcribing doesn't, so it's reckoned from the song's length (TRANSCRIBING a second of it: ~10 s for 4:48)
DECODED, SEPARATED, TRANSCRIBED = 0.03, 0.68, 0.98
TRANSCRIBING = 0.04  # seconds a second of song, about
PROGRESS_EVERY = 0.25  # seconds between looks at how far a step is
SETUP = "linux-setup.sh" if homes.LINUX else "drums-setup.sh"  # (what sets the tools up, here: the decoder...
DRUMS_SETUP = "linux-setup.sh --drums" if homes.LINUX else SETUP  # ...and the drum transcriber)
TASKPOLICY = Path("/usr/sbin/taskpolicy")


def in_background(args: list[str]) -> list[str]:
    """A heavy tool's command (separating, transcribing) run at macOS's background priority: on Apple silicon only on
    the efficiency cores, so the game and the keyboard's timing keep the fast ones (and a fanless Mac stays cool).
    Slower, out of the way. On Linux, the idle scheduling class (chrt --idle: only CPU time no one else wants), else
    nice 19."""
    if homes.LINUX:
        chrt = shutil.which("chrt")
        return [chrt, "--idle", "0", *args] if chrt else ["nice", "-n", "19", *args]
    return [str(TASKPOLICY), "-c", "background", *args] if TASKPOLICY.exists() else args


def _ready(pcm: Path) -> float | None:
    """How much of the song the separator's done (0 to 1), from its .pcm's header (frames ready of the total)."""
    try:
        with open(pcm, "rb") as f:
            head = f.read(36)
        total, ready = struct.unpack_from("<I", head, 24)[0], struct.unpack_from("<I", head, 32)[0]
    except (OSError, struct.error):
        return None
    return min(ready / total, 1.0) if total else None


def make(ref: ArrangementRef, beats: Sequence[float], game_dir: Path, tools: Path | None = None,
         stems_home: Path | None = None, say: Callable[[str], None] = lambda _text: None,
         cache: Path | None = None, progress: Callable[[float], None] = lambda _done: None,
         parts_cache: Path | None = None, pieces: dict[str, Path] | None = None,
         server: dict[str, str] | None = None) -> list[Hit]:
    """A song's drum part made (a minute or so) and kept: its audio from its archive, decoded and its drums separated
    (drums-setup.sh's rs-stems-drums, with Song Stems' model: a minute or so, the drums alone; the song split into
    its parts already, stems', in parts_cache: its drums from there, the better separator's), transcribed (ADTOF, in drums-setup.sh's Python), refined,
    aligned to the chart and snapped to its beats. How far along it is goes to progress (0 to 1) as it goes. Refined
    from the kit's pieces (refine_kit) if they're given (pieces: their WAVs, by stems.KIT's names), or if its drums are
    BS-RoFormer SW's and a split server with DrumSep is (server: {"url", "key"}): split there from them (a minute or
    so; not there, from the drum track as ever)."""
    from . import stems  # (it uses this module)
    import numpy as np
    tools = tools or tools_dir()
    stems_home = stems_home or song_stems_home()
    decoder, python = helper(tools), tools / "venv" / "bin" / "python"
    split = stems.split_with(ref, parts_cache)  # (the better separator's first)
    needs = [(decoder, "the drum separator"), (python, "the drum transcriber's Python")]
    if not homes.LINUX:
        needs.append((stems_home / "htdemucs_6s.mlmodelc", "Song Stems' model (rearmed-mods)"))
    for needed, what in needs:
        if not needed.exists():
            raise DrumsError(f"No {what} at {needed}: run tools/{DRUMS_SETUP}")
    if homes.LINUX and not split:  # (Song Stems' Linux helper separates the guitar and bass alone)
        raise DrumsError("On Linux a song's drum part is made from its parts: split it into them first "
                         "(BS-RoFormer SW)")
    if not (tools / "codebooks.bin").exists():
        codebooks(game_dir, tools / "codebooks.bin")
    with tempfile.TemporaryDirectory(prefix="rs-keylights-drums-") as work_dir:
        work = Path(work_dir)
        (work / "song.wem").write_bytes(song_audio(ref, game_dir))
        env = {**os.environ, "RS_STEMS_CACHE": str(tools), "RS_STEMS_HOME": str(stems_home)}

        def run(args: list[str], what: str, along: Callable[[float], float | None] | None = None) -> None:
            """A tool run (along: how far it is, from the time it's taken, as it goes: for progress)."""
            with tempfile.TemporaryFile("w+") as out:
                started = time.monotonic()
                tool = subprocess.Popen(in_background(args), env=env, stdout=out, stderr=subprocess.STDOUT, text=True)
                while True:
                    try:
                        code = tool.wait(PROGRESS_EVERY)
                        break
                    except subprocess.TimeoutExpired:
                        far = along(time.monotonic() - started) if along is not None else None
                        if far is not None:
                            progress(far)
                if code != 0:
                    out.seek(0)
                    raise DrumsError(f"{what} failed: {out.read().strip()[-300:]}")

        def between(start: float, end: float, done: float | None) -> float | None:
            return None if done is None else start + (end - start) * min(max(done, 0.0), 1.0)

        progress(0.0)
        say("decoding its audio")
        run([str(decoder), "decode", str(work / "song.wem"), str(work / "song.wav")], "Decoding the song")
        progress(DECODED)
        if not split:
            say("separating its drums")
            run([str(decoder), "separate", str(work / "song.wem"), "1", "drums", str(work / "rest.pcm")],
                "Separating the drums", lambda _took: between(DECODED, SEPARATED, _ready(work / "rest.pcm")))
        with wave.open(str(work / "song.wav")) as w:
            rate, channels = w.getframerate(), w.getnchannels()
            mix = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, channels)
        if split:
            say("its drums, from its parts")
            parts = stems.load(ref, mix, parts_cache, ("drums",), split[0])
            if parts is None:
                raise DrumsError("The song's parts went as its drum part was made: make it again")
            drums = parts["drums"]
            del parts, mix
        else:
            raw = (work / "rest.pcm").read_bytes()
            total, state = struct.unpack_from("<I", raw, 24)[0], struct.unpack_from("<I", raw, 28)[0]
            if state != 1:
                raise DrumsError("Separating the drums didn't finish")
            rest = np.frombuffer(raw, dtype=np.int16, offset=64, count=total * channels).reshape(-1, channels)
            drums = mix[:len(rest)].astype(np.int32)  # (in place from here: less memory while it's made)
            drums -= rest
            drums = np.clip(drums, -32768, 32767, out=drums).astype(np.int16)
            del raw, rest, mix
        progress(SEPARATED)
        with wave.open(str(work / "drums.wav"), "wb") as w:
            w.setnchannels(channels)
            w.setsampwidth(2)
            w.setframerate(rate)
            w.writeframes(drums.tobytes())
        if pieces is None and server is not None and split and split[0] == stems.ROFORMER:
            pieces = _kit_from(server, work, say)
        say("transcribing them")
        worker = files("rs_keylights").joinpath("drums_activations.py")
        expected = max(len(drums) / rate * TRANSCRIBING, 1.0)  # (it doesn't say: reckoned, never quite there)
        run([str(python), "-I", str(worker), str(work / "drums.wav"), str(work / "act.npy")], "Transcribing",
            lambda took: between(SEPARATED, TRANSCRIBED, 0.95 * min(took / expected, 1.0)))
        progress(TRANSCRIBED)
        strengths = np.load(work / "act.npy").astype(np.float32)
        mono = drums.astype(np.float32).mean(axis=1) / 32768.0
        del drums
        found = {name: wav for name, wav in (pieces or {}).items() if name in stems.KIT and wav.exists()}
        if found:
            say("refining them from the kit's pieces")
            envelopes = {name: envelope(wav) for name, wav in found.items()}
            toms = None
            if "toms" in found:
                with wave.open(str(found["toms"])) as w:
                    toms = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(
                        -1, w.getnchannels()).astype(np.float32).mean(axis=1) / 32768.0
            hits = align(refine_kit(pick(strengths), mono, rate, envelopes, toms), beats)
        else:
            hits = align(refine(pick(strengths), mono, rate), beats)
    keep(ref, hits, cache)
    progress(1.0)
    return hits


def _kit_from(server: dict[str, str], work: Path, say: Callable[[str], None]) -> dict[str, Path] | None:
    """The kit's pieces of work's drums.wav, split on a split server with DrumSep (its WAVs, in work/kit); None if it
    hasn't DrumSep, or doesn't answer, or can't (the drum track alone then, as ever)."""
    from . import splitserver, stems
    try:
        if not splitserver.has_kit(server["url"], server["key"]):
            return None
        say("splitting them into the kit's pieces (on the split server)")
        kit = work / "kit"
        kit.mkdir()
        made = splitserver.split(server["url"], server["key"], work / "drums.wav", stems.KIT, kit, from_drums=True)
    except (splitserver.SplitServerError, OSError):
        return None
    from . import partfile
    out = {}
    for name, flac in made.items():
        out[name] = kit / f"{name}.wav"
        partfile.to_wav(flac, out[name], f"Reading the split server's {name}", background=False)
        flac.unlink()
    return out


def decode(ref: ArrangementRef, game_dir: Path, out: Path, tools: Path | None = None) -> None:
    """A song's audio decoded to a WAV file (16-bit, at its own rate), its time the chart's: drums-setup.sh's
    rs-stems-drums decodes it, as it does for a drum part (a few seconds)."""
    tools = tools or tools_dir()
    decoder = helper(tools)
    if not decoder.exists():
        raise DrumsError(f"No audio decoder at {decoder}: run tools/{SETUP}")
    if not (tools / "codebooks.bin").exists():
        codebooks(game_dir, tools / "codebooks.bin")
    with tempfile.TemporaryDirectory(prefix="rs-keylights-audio-") as work_dir:
        wem = Path(work_dir) / "song.wem"
        wem.write_bytes(song_audio(ref, game_dir))
        done = subprocess.run([str(decoder), "decode", str(wem), str(out)], env={**os.environ, "RS_STEMS_CACHE": str(tools)},
                              capture_output=True, text=True)
    if done.returncode != 0 or not out.exists():
        raise DrumsError(f"Decoding the song failed: {(done.stdout + done.stderr).strip()[-300:]}")


def can_decode(tools: Path | None = None) -> bool:
    """Whether a song's audio can be decoded (decode): drums-setup.sh's decoder is there (on Linux, linux-setup.sh's,
    or Song Stems' own: helper)."""
    return helper(tools).exists()


def setup_done(tools: Path | None = None) -> bool:
    tools = tools or tools_dir()
    return helper(tools).exists() and (tools / "venv" / "bin" / "python").exists()
