"""How a song's parts (stems) are kept: on the Mac as AAC, by afconvert (sample-aligned, a few MB a part); on Linux
as 16-bit FLAC, by soundfile (libsndfile), in this process: lossless, so each part's samples are the ones made.

Linux has no afconvert, and an AAC encoder there (ffmpeg's) adds priming and padding of its own: a part out of line
with the song by any samples is heard when it's muted (other is the song less the parts: stems.mix_weights), so
there it's FLAC, up to about 20 MB a part for 4 minutes of song (a song's five, about 70 MB).
"""

from __future__ import annotations

import os
import subprocess
import wave
from pathlib import Path
from typing import Any

from . import homes

NATIVE = homes.LINUX  # (kept by soundfile, here; else by afconvert, as the Mac does)
EXT = ".flac" if NATIVE else ".m4a"
BITRATE = 256000  # a part's AAC (the Mac's)


def keep(wav: Path, out: Path, what: str, env: dict[str, str] | None = None) -> None:
    """A 16-bit WAV kept as a part, at out (its name as it's given: EXT's or not)."""
    from . import stems
    if not NATIVE:
        stems._run(["afconvert", "-f", "m4af", "-d", "aac", "-b", str(BITRATE), str(wav), str(out)],
                   dict(os.environ) if env is None else env, what)
        return
    import soundfile  # pyright: ignore[reportMissingImports]  (Linux: the drums extra's)
    try:
        samples, rate = soundfile.read(str(wav), dtype="int16", always_2d=True)
        soundfile.write(str(out), samples, rate, format="FLAC", subtype="PCM_16")
    except (OSError, RuntimeError) as exc:  # (RuntimeError: libsndfile's own)
        raise stems.StemsError(f"{what} failed: {exc}") from exc


def to_wav(source: Path, wav: Path, what: str, env: dict[str, str] | None = None, background: bool = True) -> None:
    """A part (or a split server's FLAC) as a 16-bit WAV at its own rate. On the Mac, afconvert, at the background
    priority (drums.in_background) unless background is False."""
    from . import stems
    if not NATIVE:
        args = ["afconvert", "-f", "WAVE", "-d", "LEI16", str(source), str(wav)]
        if background:
            stems._run(args, dict(os.environ) if env is None else env, what)
        else:
            subprocess.run(args, check=True, capture_output=True)
        return
    samples, rate = read(source, what)
    with wave.open(str(wav), "wb") as w:
        w.setnchannels(samples.shape[1])
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(samples.tobytes())


def read(source: Path, what: str, work: Path | None = None) -> tuple[Any, int]:
    """A part's samples (frames x channels, int16) and its rate. On the Mac, by way of a WAV in work."""
    from . import stems
    if not NATIVE:
        if work is None:
            raise ValueError("Reading a part on the Mac needs a folder to decode it in")
        import numpy as np
        wav = work / f"{source.stem}.wav"
        to_wav(source, wav, what)
        with wave.open(str(wav)) as w:
            return np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, w.getnchannels()), \
                w.getframerate()
    import soundfile  # pyright: ignore[reportMissingImports]  (Linux: the drums extra's)
    try:
        samples, rate = soundfile.read(str(source), dtype="int16", always_2d=True)
    except (OSError, RuntimeError) as exc:
        raise stems.StemsError(f"{what} failed: {exc}") from exc
    return samples, int(rate)
