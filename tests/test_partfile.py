import wave

import numpy as np
import pytest

from rs_keylights import partfile, stems


def write_wav(path, samples, rate):
    with wave.open(str(path), "wb") as w:
        w.setnchannels(samples.shape[1])
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(samples.tobytes())


@pytest.mark.parametrize("rate", [44100, 48000])
def test_a_part_kept_reads_back_at_its_rate_and_length_and_on_linux_as_it_was(tmp_path, rate):
    rng = np.random.default_rng(7)
    part = rng.integers(-20000, 20000, (rate // 2, 2)).astype(np.int16)
    write_wav(tmp_path / "part.wav", part, rate)
    kept = tmp_path / f"drums{partfile.EXT}"
    partfile.keep(tmp_path / "part.wav", kept, "Keeping the drums")
    (tmp_path / "work").mkdir()
    got, got_rate = partfile.read(kept, "Reading the drums", tmp_path / "work")
    assert got_rate == rate and got.shape == part.shape and got.dtype == np.int16
    partfile.to_wav(kept, tmp_path / "back.wav", "Reading the drums")
    with wave.open(str(tmp_path / "back.wav")) as w:
        assert (w.getnframes(), w.getnchannels(), w.getframerate(), w.getsampwidth()) == (len(part), 2, rate, 2)
        back = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).reshape(-1, 2)
    assert np.array_equal(back, got)
    if partfile.NATIVE:  # (FLAC: every sample as it was, none before or after it)
        assert np.array_equal(got, part)
        assert kept.read_bytes()[:4] == b"fLaC"


@pytest.mark.skipif(not partfile.NATIVE, reason="Linux keeps parts as FLAC")
def test_on_linux_a_part_that_cant_be_read_says_so(tmp_path):
    (tmp_path / "bad.flac").write_bytes(b"not a part")
    with pytest.raises(stems.StemsError, match="Reading the bass failed"):
        partfile.read(tmp_path / "bad.flac", "Reading the bass")
    assert partfile.EXT == ".flac" and stems.CACHE_MOST == 6_000_000_000
