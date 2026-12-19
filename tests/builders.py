"""Small .sng and .psarc files for the tests, in the game's formats (no game files needed)."""

from __future__ import annotations

import json
import struct
import zlib
from dataclasses import dataclass, field

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

from rs_keylights import keys
from rs_keylights.psarc import CFB


@dataclass
class N:
    """A note record: one string and fret, or a chord (chord >= 0)."""

    time: float
    string: int = 0
    fret: int = 0
    sustain: float = 0.0
    mask: int = 0
    chord: int = -1
    iteration: int = 0
    bends: int = 0
    slide_to: int = -1
    slide_off_to: int = -1
    vibrato: int = 0
    bend_points: list[tuple[float, float]] = field(default_factory=list)  # (when, semitones), after the bends' zeros
    chord_notes: int = -1  # its chord's strings' techniques (Song.chord_notes)
    pick: int = -1  # its pick direction (1: up)


@dataclass
class Song:
    levels: dict[int, list[N]] = field(default_factory=dict)
    phrase_levels: list[int] = field(default_factory=lambda: [0])  # max difficulty per phrase
    iterations: list[int] = field(default_factory=lambda: [0])  # phrase of each iteration
    chords: list[tuple[int, ...]] = field(default_factory=list)  # six frets, -1 for unplayed
    tuning: tuple[int, ...] = (0, 0, 0, 0, 0, 0)
    capo: int = -1
    length: float = 60.0
    vocals: int = 0
    beats: list[float] = field(default_factory=lambda: [0.0])
    sections: list[tuple[str, float, float]] = field(default_factory=list)  # name, start, end
    chord_names: list[str] = field(default_factory=list)  # each chord's, as charted ("c" without)
    shapes: dict[int, list[tuple[int, float, float]]] = field(default_factory=dict)  # each level's: chord, start, end
    tone_changes: list[tuple[float, int]] = field(default_factory=lambda: [(1.0, 1)])  # when, and to which (A to D)
    chord_notes: list[dict] = field(default_factory=list)  # each: masks, slides, slides_off, vibratos (6 each), bends
    anchors: dict[int, list[tuple[float, int]]] = field(default_factory=dict)  # each level's: when, the fret
    arpeggios: dict[int, list[tuple[int, float, float]]] = field(default_factory=dict)  # each level's: chord, start, end
    chord_masks: list[int] = field(default_factory=list)  # each chord template's mask (1: an arpeggio's; none: 0)
    # ({string: [(when, semitones)]})


def array(records: list[bytes]) -> bytes:
    return struct.pack("<i", len(records)) + b"".join(records)


def note_record(n: N) -> bytes:
    points = [(0.0, 0.0)] * n.bends + n.bend_points
    return (
        struct.pack("<IIIfbbbbiiii", n.mask, 0, 0, n.time, n.string, n.fret, 0, 4, n.chord, n.chord_notes, 0,
                    n.iteration)
        + struct.pack("<2h3h7bh", -1, -1, -1, -1, -1, n.slide_to, n.slide_off_to, -1, -1, n.pick, 0, -1, n.vibrato)
        + struct.pack("<ffi", n.sustain, 0.0, len(points))
        + b"".join(struct.pack("<ff4x", at, step) for at, step in points)
    )


def chord_notes_record(c: dict) -> bytes:
    out = struct.pack("<6I", *c.get("masks", [0] * 6))
    for string in range(6):
        points = c.get("bends", {}).get(string, [])
        out += b"".join(struct.pack("<ff4x", at, step) for at, step in points) + b"\x00" * (12 * (32 - len(points)))
        out += struct.pack("<i", len(points))
    return (out + struct.pack("<6b", *c.get("slides", [-1] * 6)) + struct.pack("<6b", *c.get("slides_off", [-1] * 6))
            + struct.pack("<6h", *c.get("vibratos", [0] * 6)))


def sng_plain(song: Song) -> bytes:
    out = array([struct.pack("<fhhii", beat, i // 4, i % 4, 0, 0) for i, beat in enumerate(song.beats)])  # (4 to a bar)
    out += array([struct.pack("<4b2i32s", 0, 0, 0, 0, level, 1, b"p") for level in song.phrase_levels])
    names = [name.encode() for name in song.chord_names] + [b"c"] * len(song.chords)
    masks = song.chord_masks or [0] * len(song.chords)
    out += array([struct.pack("<I6b6b6i32s", mask, *frets, *([-1] * 6), *([-1] * 6), name)
                  for frets, name, mask in zip(song.chords, names, masks)])
    out += array([chord_notes_record(c) for c in song.chord_notes])
    out += array([struct.pack("<fif48s", 0.0, 60, 0.5, b"la")] * song.vocals)
    if song.vocals:
        out += array([]) + array([]) + array([])  # symbols
    out += array([struct.pack("<iff3i", phrase, 0.0, 0.0, 0, 0, 0) for phrase in song.iterations])
    out += array([])  # phrase extra info
    out += struct.pack("<i", 1) + struct.pack("<i", 0) + array([struct.pack("<i", 0)])  # new linked difficulties
    out += array([]) + array([]) + array([struct.pack("<fi", *change) for change in song.tone_changes]) + array([])
    # (actions, events, tone changes, DNA)
    out += array([struct.pack("<32siffii36s", name.encode(), 1, start, end, 0, 0, b"") for name, start, end in song.sections])
    out += struct.pack("<i", len(song.levels))
    for difficulty, notes in song.levels.items():
        anchors = [struct.pack("<4fb3xii", at, at + 1, at, at, fret, 4, 0) for at, fret in song.anchors.get(difficulty, [])]
        out += struct.pack("<i", difficulty) + array(anchors) + array([])  # anchors, their extensions
        out += array([struct.pack("<iffff", *shape, 0.0, 0.0) for shape in song.shapes.get(difficulty, [])])
        out += array([struct.pack("<iffff", *shape, 0.0, 0.0) for shape in song.arpeggios.get(difficulty, [])])
        out += array([note_record(n) for n in notes])
        out += array([]) + array([]) + array([])
    out += struct.pack("<4d2fb32shf", 0, 0, 0, 0, 0, 0, song.capo, b"", 0, song.length)
    out += array([struct.pack("<h", t) for t in song.tuning])
    out += struct.pack("<ffi", 0.0, 0.0, max(song.levels, default=0))
    return out


def sng(song: Song, iv: bytes = bytes(range(16))) -> bytes:
    plain = sng_plain(song)
    body = struct.pack("<I", len(plain)) + zlib.compress(plain)
    encryptor = Cipher(algorithms.AES(keys.get("chart-mac")), modes.CTR(iv)).encryptor()
    return struct.pack("<II", 0x4A, 3) + iv + encryptor.update(body) + encryptor.finalize() + b"\x00" * 56


def psarc(files: dict[str, bytes], encrypt: bool = True, block_size: int = 0x10000) -> bytes:
    names = list(files)
    contents = ["\n".join(names).encode()] + [files[name] for name in names]
    entry_size = 30
    blocks: list[bytes] = []
    entries = []
    for content in contents:
        first = len(blocks)
        for start in range(0, max(len(content), 1), block_size):
            raw = content[start:start + block_size]
            packed = zlib.compress(raw)
            blocks.append(packed if len(packed) < len(raw) else raw)
        entries.append((first, len(content)))
    toc_length = 32 + len(contents) * entry_size + 2 * len(blocks)
    offset = toc_length
    toc = b""
    for first, length in entries:
        toc += b"\x00" * 16 + first.to_bytes(4, "big") + length.to_bytes(5, "big") + offset.to_bytes(5, "big")
        offset += sum(len(b) for b in blocks[first:first + max(1, -(-length // block_size))])
    toc += b"".join((len(b) if len(b) < block_size else 0).to_bytes(2, "big") for b in blocks)
    if encrypt:
        encryptor = Cipher(algorithms.AES(keys.get("archive")), CFB(keys.get("archive-iv"))).encryptor()
        toc = encryptor.update(toc) + encryptor.finalize()
    header = struct.pack(">4sI4sIIIII", b"PSAR", 0x00010004, b"zlib", toc_length, entry_size, len(contents), block_size,
                         4 if encrypt else 0)
    return header + toc + b"".join(blocks)


def manifest(persistent_id: str, sng_name: str, name: str, song: str = "Song", artist: str = "Artist",
             song_key: str = "SongKey", extra: dict | None = None) -> bytes:
    return json.dumps({"Entries": {persistent_id: {"Attributes": {
        "PersistentID": persistent_id, "SongKey": song_key, "ArrangementName": name,
        "SongName": song, "ArtistName": artist,
        "SongAsset": f"urn:application:musicgame-song:{sng_name}",
        **(extra or {}),
    }}}}).encode()


def song_archive(key: str, parts: dict[str, tuple[str, Song]], extra: dict | None = None,
                 more: dict[str, bytes] | None = None, **names: str) -> bytes:
    """parts: {part: (persistent id, Song)}; extra: more manifest attributes (album, year...); more: more files"""
    files: dict[str, bytes] = dict(more or {})
    for part, (persistent_id, song) in parts.items():
        files[f"songs/bin/macos/{key}_{part}.sng"] = sng(song)
        files[f"manifests/songs_dlc_{key}/{key}_{part}.json"] = manifest(
            persistent_id, f"{key}_{part}", part.capitalize(), song_key=key, extra=extra, **names)
    return psarc(files)


def dds(width: int, height: int, fourcc: bytes, data: bytes) -> bytes:
    """A DDS texture, as the game's are: DXT1 or DXT5 (fourcc, data its blocks), or b"" for 32-bit BGRA (data its
    pixels, a row at a time), with no mipmaps."""
    if fourcc:
        flags, pitch, format_ = 0x81007, len(data), struct.pack("<2I4s5I", 32, 0x4, fourcc, 0, 0, 0, 0, 0)
    else:
        flags, pitch = 0x100F, width * 4
        format_ = struct.pack("<2I4s5I", 32, 0x41, b"\0" * 4, 32, 0xFF0000, 0xFF00, 0xFF, 0xFF000000)
    return (b"DDS " + struct.pack("<7I44x", 124, flags, height, width, pitch, 0, 0) + format_
            + struct.pack("<5I", 0x1000, 0, 0, 0, 0) + data)


def dxt1(top: int, bottom: int) -> bytes:
    """A DXT1 block (4x4) of two RGB565 colours: its top two rows the first, its bottom two the second."""
    first, second = max(top, bottom), min(top, bottom)  # (the first the greater: its four-colour mode)
    rows = [0x00 if top == first else 0x55] * 2 + [0x55 if top == first else 0x00] * 2
    return struct.pack("<HH4B", first, second, *rows)
