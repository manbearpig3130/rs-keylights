from __future__ import annotations

import argparse
import json
import os
import signal
import sys
import time
import wave
from pathlib import Path
from typing import Sequence, TextIO

from . import dnafxtone, drums, homes, midiexport, pcsongs, sampler, songlistfix
from .follow import DEFAULT_OVERLAY_PORT, Follower, OverlayClient
from .gui import DEFAULT_GUI_PORT, part_order, song_export
from .pedal import remember_names
from .pedalwriter import PedalWriter
from .keyboard import DEFAULT_CHANNEL, DEFAULT_PORT, Keyboard, KeyboardError
from .lights import LIGHTS_EARLY, MIN_PERIOD
from .listen import BASS_LOWEST, DEVICE as GUITAR_INPUT, HOP, LOWEST, NO_PORTAUDIO, RATE, Detector
from .library import NO_NOTES, ArrangementRef, SongIndex, read_arrangements
from .player import play
from .priority import settle
from .psarc import ArchiveError
from .riffloop import RiffLoop
from .tonemessages import SOURCE, ToneSender, read_rig, virtual_source
from .parts import Part, plan, player_for
from .sng import SngError, note_name
from .sound import BASS_TONE, GUITAR_TONE, KEYBOARD_CHANNELS, PINCH_TONE, SoundChoice
from .tones import DRUM_SET_BANK, DRUM_SETS, TONES, Tone, find_tones, tone

GAME_DIR_ENV = "RS_KEYLIGHTS_GAME_DIR"
REARMED_GAME_DIR = homes.rearmed_home() / "game-dir"  # (the Mac's: where its copy of the game is)
STEAM_GAME_DIR = Path.home() / "Library" / "Application Support" / "Steam" / "steamapps" / "common" / "Rocksmith2014"
PART_ORDER = ("lead", "rhythm", "combo", "bass")


def main(argv: Sequence[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    try:
        return args.handler(args)
    except (KeyboardError, ArchiveError, SngError, ValueError, OSError) as exc:
        print(f"rs-keylights: {exc}", file=sys.stderr)
        return 1


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="rs-keylights",
        description="Light a keyboard's keys with Rocksmith 2014's notes.",
    )
    parser.add_argument("--midi-port", default=DEFAULT_PORT, help=f"MIDI output, or part of its name (default: {DEFAULT_PORT})")
    parser.add_argument("--channel", type=int, default=DEFAULT_CHANNEL,
                        help=f"the keyboard's navigate channel, whose notes light keys (default: {DEFAULT_CHANNEL})")
    parser.add_argument("--game-dir", type=Path, help=f"the Rocksmith2014 folder (default: RS Re-ARMed's, or ${GAME_DIR_ENV})")
    commands = parser.add_subparsers(dest="command", required=True)

    follow = commands.add_parser("follow", help="light the keys with the song Rocksmith plays (silently, unless --sound)")
    follow.add_argument("--overlay-port", type=int, default=DEFAULT_OVERLAY_PORT,
                        help=f"RS Companion's stream overlay port (default: {DEFAULT_OVERLAY_PORT})")
    follow.add_argument("--offset-ms", type=float, default=0.0, help="light the keys this much earlier (negative: later)")
    follow.add_argument("--sound", action="store_true", help="play the notes too, not just light the keys")
    add_light_options(follow)
    add_sound_options(follow, "with --sound, ")
    follow.add_argument("--trace", type=Path, metavar="FILE",
                        help="write what RS Companion reports to FILE (JSON lines), to look into timing problems")
    follow.set_defaults(handler=run_follow)

    play_parser = commands.add_parser("play", help="play an arrangement on the keyboard, with lights and sound")
    play_parser.add_argument("song", help="a .psarc file, or part of a song's name, artist or file name")
    play_parser.add_argument("parts", nargs="*", metavar="part",
                             help="lead, rhythm, bass, ...: one or more, played together (default: the first of lead, "
                                  "rhythm, bass)")
    play_parser.add_argument("--from", dest="start", type=float, default=0.0, metavar="SECONDS", help="start at this song position")
    play_parser.add_argument("--speed", type=float, default=1.0, help="playback speed (default: 1)")
    play_parser.add_argument("--silent", action="store_true", help="lights only")
    add_light_options(play_parser)
    play_parser.add_argument("--lights", metavar="PART[=N],...",
                             help="which parts light keys, and how many each (4 in all): e.g. lead=2,rhythm=2, or "
                                  "lead,rhythm (2 each), or none (default: the first part, 4)")
    add_sound_options(play_parser, "")
    play_parser.set_defaults(handler=run_play)

    tones = commands.add_parser("tones", help="list the keyboard's tones, for play --tone")
    tones.add_argument("text", nargs="?", help="only tones whose name or group contains this (e.g. organ, lead)")
    tones.set_defaults(handler=run_tones)

    drums_parser = commands.add_parser("drums", help="make a song's drum part from its audio (a minute or so: the tools "
                                                     "from tools/drums-setup.sh); the page plays it along")
    drums_parser.add_argument("song", nargs="?", help="a .psarc file, or part of a song's name, artist or file name")
    drums_parser.add_argument("--again", action="store_true", help="make it again, if it's made")
    drums_parser.add_argument("--made", action="store_true",
                              help="make every song's part again that was made before (as an update needs: a minute "
                                   "or so each)")
    drums_parser.set_defaults(handler=run_drums)

    sample = commands.add_parser("sample-drums", help="record the keyboard's drums, one WAV file each (its output "
                                                      "plugged into an audio input): for a sampler, such as a "
                                                      "Novation Circuit")
    sample.add_argument("-o", "--output", type=Path, metavar="FOLDER",
                        help="where the samples go (default: ~/Music/Casio drums; a kit chosen: a folder in it)")
    sample.add_argument("--input", metavar="NAME", help="the audio input the keyboard is plugged into, or part of its "
                                                        "name (default: the Mac's own; --list shows them)")
    sample.add_argument("--channels", metavar="N[,N]", help="which of its inputs, from 1 (default: found by striking "
                                                            "the snare; two: a stereo pair)")
    sample.add_argument("--notes", metavar="N,N...", help="the drums to record, by General MIDI note (default: "
                                                          "35 to 59: the kit, its cymbals and percussion)")
    sample.add_argument("--velocity", type=int, default=120, metavar="1-127", help="how hard each is struck (default: 120)")
    sample.add_argument("--kit", metavar="NAME", help="one of the keyboard's drum kits, chosen first: part of its name "
                                                      "(standard, room, power, synth, brush, orchestra) or its "
                                                      "program number; into a folder of its name")
    sample.add_argument("--all-kits", action="store_true", help="every one of its kits, each into a folder of its "
                                                                "name (a minute or so each)")
    sample.add_argument("--reverb", action="store_true", help="keep the keyboard's reverb on them (default: dry)")
    sample.add_argument("--list", action="store_true", help="list the audio inputs there are, and stop")
    sample.set_defaults(handler=run_sample_drums)

    midi = commands.add_parser("midi", help="save a song as a MIDI file for a DAW: its parts, tempo map, sections, "
                                            "chords, lyrics and drum part (if made)")
    midi.add_argument("song", help="a .psarc file, or part of a song's name, artist or file name")
    midi.add_argument("-o", "--output", type=Path, metavar="PATH",
                      help="the file, or a folder to save it in (default: 'Artist - Title.mid' here)")
    midi.add_argument("--audio", action="store_true",
                      help="the song's audio beside it too, as a WAV lined up with it (the tools from "
                           "tools/drums-setup.sh decode it)")
    midi.set_defaults(handler=run_midi)

    dnafx = commands.add_parser("dnafx-tone", help="save a song's tones as presets for a DNAfx GiT Core (.phb files, "
                                                    "for its editor to import): the gear both have as the same model")
    dnafx.add_argument("song", help="a .psarc file, or part of a song's name, artist or file name")
    dnafx.add_argument("-o", "--output", type=Path, default=Path("."), metavar="DIR", help="where (default: here)")
    dnafx.add_argument("--to-pedal", type=int, nargs="?", const=dnafxtone.SONG_SLOTS[0], metavar="SLOT",
                       help=f"write them to the pedal too, from this slot on (default {dnafxtone.SONG_SLOTS[0]}), in "
                            f"the slots for song presets ({dnafxtone.SONG_SLOTS[0]} to {dnafxtone.SONG_SLOTS[-1]}) only; "
                            "what's there first saved in ~/Music/DNAfx backups, each read back to check")
    dnafx.set_defaults(handler=run_dnafx_tone)

    pc = commands.add_parser("pc-songs", help="make the PC's song archives (*_p.psarc) of songs with no Mac archive "
                                              "Mac ones, in the game's dlc/from-pc, for the Mac game and the page "
                                              "(those made already kept; quick when nothing's new)")
    pc.add_argument("--from", dest="folders", type=Path, action="append", metavar="DIR",
                    help="a folder with PC archives (and its folders); default: the Steam game's dlc RS Re-ARMed's "
                         "copy is made from, and the game's own dlc")
    pc.add_argument("--dry-run", action="store_true", help="just say what it would make and remove")
    pc.set_defaults(handler=run_pc_songs)

    scroll = commands.add_parser("song-list-fix", help="make the song list's scroll bar grabbable wherever it is "
                                                       "(in RS Re-ARMed's menu overlay; cache.psarc isn't changed; "
                                                       "quick when it's done already)")
    scroll.add_argument("--undo", action="store_true", help="the song list as the game has it again")
    scroll.set_defaults(handler=run_song_list_fix)

    index = commands.add_parser("index", help="update the index of the game's songs")
    index.set_defaults(handler=run_index)

    song_tones = commands.add_parser(
        "song-tones", help="send each song's tones as Rocksmith plays them, as RS Companion's song tone messages do "
                           "(for dnafx-preset listen --midi-source \"Rocksmith Tones\"), from the game itself: no RS "
                           "Companion needed, its presets.json and settings used if they're there")
    song_tones.add_argument("--source", default=SOURCE, help=f"the MIDI source's name (default: {SOURCE})")
    song_tones.add_argument("--no-pedal", action="store_true",
                            help="don't write the tones whose amps a DNAfx GiT has as presets on it as each song loads "
                                 f"(in slots {dnafxtone.SONG_SLOTS[0]} to {dnafxtone.SONG_SLOTS[-1]}, for dnafx-preset's "
                                 "listener to switch to)")
    song_tones.set_defaults(handler=run_song_tones)

    gui = commands.add_parser("gui", help="a page in the browser to pick songs, parts and tones, and play or follow")
    gui.add_argument("--port", type=int, default=DEFAULT_GUI_PORT, help=f"its port on 127.0.0.1 (default: {DEFAULT_GUI_PORT})")
    gui.add_argument("--overlay-port", type=int, default=DEFAULT_OVERLAY_PORT,
                     help=f"RS Companion's stream overlay port, for following (default: {DEFAULT_OVERLAY_PORT})")
    gui.add_argument("--no-browser", action="store_true", help="don't open the page in the browser")
    gui.add_argument("--trace", type=Path, metavar="FILE",
                     help="append what RS Companion reports while following (and the timing made of it) to FILE, "
                          "one JSON object a line, to look into how it went")
    gui.add_argument("--lan", action="store_true",
                     help="answer on the network too, so a phone on the same Wi-Fi can use the page: it prints a link "
                          "with a key to open there once")
    gui.set_defaults(handler=run_gui)

    launchkey = commands.add_parser("launchkey", help="show what a Launchkey MK4 sends as the page's remote, to check "
                                                      "its buttons, strips and Scale button (quit the page first)")
    launchkey.add_argument("--seconds", type=float, default=30, help="how long to listen (default: 30)")
    launchkey.set_defaults(handler=run_launchkey)

    listen = commands.add_parser("listen", help="show the notes heard on a guitar's input (the Rocksmith cable), to "
                                                "check how it hears them (needs: pip install -e \".[listen]\")")
    listen.add_argument("--device", default=GUITAR_INPUT, help=f"the audio input (default: {GUITAR_INPUT})")
    listen.add_argument("--bass", action="store_true", help="listen for a bass's lower notes")
    listen.add_argument("--seconds", type=float, default=30, help="how long to listen (default: 30)")
    listen.add_argument("--record", metavar="FILE", help="save what it hears to a WAV file too (to hear it again with "
                                                         "--replay)")
    listen.add_argument("--replay", metavar="FILE", help="hear a WAV file (one saved with --record) instead of the "
                                                         "input")
    listen.set_defaults(handler=run_listen)
    return parser


def add_light_options(parser: argparse.ArgumentParser) -> None:
    parser.add_argument("--lights-early", type=float, default=LIGHTS_EARLY * 1000, metavar="MS",
                        help=f"light the keys this much before the notes (default: {LIGHTS_EARLY * 1000:g}; "
                             f"the LK-170's lights look late without)")
    parser.add_argument("--fastest-flash", type=float, default=MIN_PERIOD * 1000, metavar="MS",
                        help=f"a key's repeats closer than this flash on every other note (default: "
                             f"{MIN_PERIOD * 1000:g}; the LK-170 can't show faster ones apart)")


def add_sound_options(parser: argparse.ArgumentParser, when: str) -> None:
    each = "; PART=... for one part only (repeat the option for others)"
    parser.add_argument("--tone", action="append", metavar="[PART=]TONE",
                        help=f"{when}the keyboard's tone, by number or name (default: {GUITAR_TONE} "
                             f"{tone(GUITAR_TONE).name}, or {BASS_TONE} {tone(BASS_TONE).name} for bass){each}; see 'tones'")
    parser.add_argument("--mute-tone", action="append", metavar="[PART=]TONE",
                        help=f"{when}a tone for palm-muted notes, e.g. 077 MUTE GUITAR{each}")
    parser.add_argument("--pinch-tone", action="append", metavar="[PART=]TONE",
                        help=f"{when}a tone for pinch harmonics' squeals (default: {PINCH_TONE} {tone(PINCH_TONE).name}; "
                             f"0 for the part's own){each}")
    parser.add_argument("--real-pitch", action="store_true",
                        help=f"{when}sound the notes at their own pitch, not the lit keys' (moved into the keyboard's range)")


def for_part(value: str) -> tuple[str | None, str]:
    """'lead=178' -> ('lead', '178'); '178' -> (None, '178')."""
    if "=" in value:
        part, text = value.split("=", 1)
        return part.strip().lower() or None, text.strip()
    return None, value.strip()


def sound_choice(args: argparse.Namespace, sound: bool, without: str) -> SoundChoice | None:
    """The checked sound options, or None after printing why they can't be used."""
    given = [name for name, value in (("--tone", args.tone), ("--mute-tone", args.mute_tone),
                                      ("--pinch-tone", args.pinch_tone), ("--real-pitch", args.real_pitch)) if value]
    if not sound:
        if given:
            print(f"rs-keylights: {given[0]} {without}", file=sys.stderr)
            return None
        return SoundChoice({}, {}, {}, False)
    tables: list[dict[str | None, Tone | None]] = []
    for values in (args.tone, args.pinch_tone, args.mute_tone):
        table: dict[str | None, Tone | None] = {}
        for value in values or []:
            part, text = for_part(value)
            if values is args.pinch_tone and text in ("0", "same"):  # (on the part's own tone)
                table[part] = None
                continue
            chosen = choose_tone(text, bass=False)
            if chosen is None:
                return None
            table[part] = chosen
        tables.append(table)
    tables[1].setdefault(None, tone(PINCH_TONE))
    return SoundChoice(tables[0], tables[1], tables[2], args.real_pitch)


def lights_for(spec: str | None, parts: list[str]) -> dict[str, int] | None:
    """How many keys each part lights (4 in all), from --lights; None after printing why not."""
    if not spec:
        return {parts[0]: 4}
    if spec.strip().lower() == "none":
        return {}
    counts: dict[str, int | None] = {}
    for item in (x.strip() for x in spec.split(",") if x.strip()):
        part, _, count = item.partition("=")
        part = part.strip().lower()
        if part not in parts:
            print(f"rs-keylights: --lights {part}: not one of the parts playing ({', '.join(parts)})", file=sys.stderr)
            return None
        if count and not (count.strip().isdigit() and 1 <= int(count) <= 4):
            print(f"rs-keylights: --lights {item}: 1 to 4 keys", file=sys.stderr)
            return None
        counts[part] = int(count) if count else None
    given = sum(c for c in counts.values() if c)
    unset = [p for p, c in counts.items() if c is None]
    if unset:
        left = 4 - given
        if left < len(unset):
            print("rs-keylights: --lights: the keyboard lights 4 keys at most", file=sys.stderr)
            return None
        for i, part in enumerate(unset):
            counts[part] = left // len(unset) + (1 if i < left % len(unset) else 0)
    if sum(c for c in counts.values() if c) > 4:
        print("rs-keylights: --lights: the keyboard lights 4 keys at most", file=sys.stderr)
        return None
    return {p: c for p, c in counts.items() if c}


def game_dir(args: argparse.Namespace) -> Path:
    if args.game_dir is not None:
        found = args.game_dir.expanduser()
    elif os.environ.get(GAME_DIR_ENV):
        found = Path(os.environ[GAME_DIR_ENV]).expanduser()
    elif REARMED_GAME_DIR.is_file():
        found = Path(REARMED_GAME_DIR.read_text().strip())
    elif homes.LINUX:  # (RS Re-ARMed's Linux edition: its copy is always in its home)
        found = homes.rearmed_game_dir()
    else:
        found = STEAM_GAME_DIR
    if not (found / "dlc").is_dir() and not (found / "songs.psarc").is_file():
        raise ValueError(f"No Rocksmith songs in {found}; is its drive connected? Choose another with --game-dir")
    return found


def open_index(args: argparse.Namespace) -> SongIndex:
    index = SongIndex(game_dir(args))
    first = len(index) == 0

    def progress(done: int, total: int) -> None:
        if first and (done % 25 == 0 or done == total):
            print(f"\rIndexing songs: {done}/{total}", end="" if done < total else "\n", flush=True)

    index.refresh(progress)
    return index


def run_index(args: argparse.Namespace) -> int:
    index = open_index(args)
    print(f"{len(index)} arrangements in {index.game_dir}")
    return 0


def run_song_tones(args: argparse.Namespace) -> int:
    index = open_index(args)
    try:
        out = virtual_source(args.source)
    except ImportError:
        print("rs-keylights: python-rtmidi is required: pip install python-rtmidi", file=sys.stderr)
        return 1

    def say(message: str) -> None:
        print(f"{time.strftime('%H:%M:%S')} {message}", flush=True)

    def quit_(_signal: int, _frame: object) -> None:
        raise KeyboardInterrupt  # (the game quit: RS Re-ARMed's sidekicks stop it so)

    for stop in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(stop, quit_)
    say(f"{len(index)} arrangements. Sending the song tones on the MIDI source '{args.source}'. Ctrl-C stops.")
    try:
        ToneSender(RiffLoop(), index, out, status=say, pedal=None if args.no_pedal else PedalWriter(status=say)).run()
    except KeyboardInterrupt:
        pass
    finally:
        out.close_port()
    return 0


TRACE_MOST = 20 << 20  # bytes: a trace file bigger than this, as it's opened, is kept as FILE.1 and a new one begun


def open_trace(path: Path) -> TextIO:
    """A trace file to append to (--trace): begun again when it's grown past TRACE_MOST, the last one kept beside it."""
    try:
        if path.stat().st_size > TRACE_MOST:
            path.replace(path.with_name(path.name + ".1"))
    except OSError:
        pass
    return open(path, "a")


def run_follow(args: argparse.Namespace) -> int:
    choice = sound_choice(args, args.sound, "needs --sound")
    if choice is None:
        return 1
    index = open_index(args)
    keyboard = Keyboard(args.midi_port, args.channel)
    keyboard.open()
    trace = open_trace(args.trace) if args.trace else None
    print(f"{len(index)} arrangements. Lighting keys{' with sound' if args.sound else ''} on '{args.midi_port}', "
          f"channel {args.channel}. Ctrl-C stops.")

    def record(entry: dict[str, object]) -> None:
        if trace is not None:
            trace.write(json.dumps(entry) + "\n")
            trace.flush()

    follower = Follower(
        OverlayClient(args.overlay_port), index, keyboard, offset=args.offset_ms / 1000,
        status=lambda message: print(message, flush=True),
        voices_for=choice.voices if args.sound else None,
        trace=record if trace is not None else None,
        lights_early=args.lights_early / 1000,
        fastest_flash=args.fastest_flash / 1000,
    )
    try:
        follower.run()
    except KeyboardInterrupt:
        pass
    finally:
        keyboard.close()
        if trace is not None:
            trace.close()
    return 0


def run_gui(args: argparse.Namespace) -> int:
    import webbrowser

    from .gui import Gui, GuiServer

    index = open_index(args)
    overrides: dict[str, object] = {}
    if args.midi_port != DEFAULT_PORT:
        overrides["midi_port"] = args.midi_port
    if args.channel != DEFAULT_CHANNEL:
        overrides["channel"] = args.channel
    trace = open_trace(args.trace) if args.trace else None

    def record(entry: dict[str, object]) -> None:  # (from the following thread)
        if trace is not None:
            trace.write(json.dumps(entry) + "\n")
            trace.flush()

    gui = Gui(index, overlay_port=args.overlay_port, overrides=overrides, trace=record if trace is not None else None)
    settle()  # (the index, out of the full garbage collections' way: they'd hold up the song's notes and audio)
    try:
        server = GuiServer(gui, args.port, lan=args.lan)
    except OSError as exc:
        raise OSError(f"Port {args.port} is in use ({exc.strerror}): is rs-keylights gui already running? "
                      f"Or choose another with --port") from exc
    print(f"{len(index)} arrangements. rs-keylights is at {server.url} . Ctrl-C stops.", flush=True)
    gui.start_watch()
    for url in server.phone_urls():
        print(f"On a phone on the same Wi-Fi, open once: {url}", flush=True)
    if not args.no_browser:
        webbrowser.open(server.url)

    def quit_(_signal: int, _frame: object) -> None:
        raise KeyboardInterrupt  # quit, or the terminal closed: stop as Ctrl-C does, giving the Launchkey back

    for stop in (signal.SIGTERM, signal.SIGHUP):
        signal.signal(stop, quit_)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        gui.close()
        server.server_close()
        if trace is not None:
            trace.close()
    return 0


def run_listen(args: argparse.Namespace) -> int:
    """Prints the notes heard as they change, when, with the pitch played and how loud."""
    try:
        import numpy as np
        import sounddevice
    except ImportError:
        print('Needs numpy and sounddevice: pip install -e ".[listen]"', file=sys.stderr)
        return 1
    except OSError:
        print(f"rs-keylights: {NO_PORTAUDIO}", file=sys.stderr)
        return 1
    lowest = BASS_LOWEST if args.bass else LOWEST
    shown: tuple[int, ...] | None = None

    def hear(detector: Detector, samples: object, at: float) -> None:
        nonlocal shown
        heard = detector.feed(samples)
        if heard != shown:
            played = f"{detector.pitch:.2f}" if detector.pitch is not None else "-"
            print(f"{at:7.2f} s  {' '.join(note_name(p) for p in heard) or '-':16} pitch {played:>6}  level "
                  f"{detector.level:.4f}", flush=True)
            shown = heard

    if args.replay:
        try:
            with wave.open(args.replay, "rb") as wav:
                rate, width, channels = wav.getframerate(), wav.getsampwidth(), wav.getnchannels()
                frames = wav.readframes(wav.getnframes())
        except (OSError, EOFError, wave.Error) as exc:
            print(f"Can't read {args.replay}: {exc}", file=sys.stderr)
            return 1
        if width != 2:
            print(f"{args.replay} isn't 16-bit (as --record saves)", file=sys.stderr)
            return 1
        sound = np.frombuffer(frames, dtype="<i2").reshape(-1, channels)[:, 0] / 32768.0
        detector = Detector(rate=rate, lowest=lowest)
        for i in range(0, len(sound) - HOP + 1, HOP):
            hear(detector, sound[i:i + HOP], i / rate)
        return 0
    detector = Detector(lowest=lowest)
    recording: wave.Wave_write | None = None
    print(f"Listening to {args.device} for {args.seconds:g} s: play some notes", flush=True)
    try:
        if args.record:
            recording = wave.open(args.record, "wb")
            recording.setnchannels(1)
            recording.setsampwidth(2)
            recording.setframerate(RATE)
        with sounddevice.InputStream(samplerate=RATE, channels=1, device=args.device, blocksize=HOP,
                                     dtype="float32") as stream:
            start = time.monotonic()
            while time.monotonic() < start + args.seconds:
                samples, _overflowed = stream.read(HOP)
                if recording is not None:
                    recording.writeframes((np.clip(samples[:, 0], -1.0, 1.0) * 32767).astype("<i2").tobytes())
                hear(detector, samples[:, 0], time.monotonic() - start)
    except KeyboardInterrupt:
        pass
    except Exception as exc:
        print(f"Can't listen to {args.device}: {exc}", file=sys.stderr)
        return 1
    finally:
        if recording is not None:
            recording.close()
            print(f"Saved it to {args.record}", flush=True)
    return 0


def run_launchkey(args: argparse.Namespace) -> int:
    from .launchkey import Launchkey

    launchkey = Launchkey()
    if not launchkey.open():
        print("rs-keylights: no Launchkey MK4 found (is it plugged in?)", file=sys.stderr)
        return 1
    print(f"{launchkey.name}, as the remote: press its buttons and Scale, turn its knobs and slide its strips "
          f"({args.seconds:g} seconds, Ctrl-C stops).", flush=True)
    try:
        end = time.monotonic() + args.seconds
        while time.monotonic() < end:
            for port, message, event in launchkey.received():
                print(f"{port:4} {' '.join(f'{byte:02X}' for byte in message):12}  {event or ''}", flush=True)
            time.sleep(0.01)
    except KeyboardInterrupt:
        pass
    finally:
        launchkey.close()
    return 0


def run_tones(args: argparse.Namespace) -> int:
    found = find_tones(args.text) if args.text else list(TONES)
    if not found:
        print(f"rs-keylights: no tone matches '{args.text}'", file=sys.stderr)
        return 1
    group = None
    for t in found:
        if t.group != group:
            group = t.group
            print(group)
        print(f"  {t.number:03d}  {t.name}")
    return 0


def choose_tone(text: str | None, bass: bool) -> Tone | None:
    if text is None:
        return tone(BASS_TONE if bass else GUITAR_TONE)
    found = find_tones(text)
    if len(found) == 1:
        return found[0]
    if not found:
        print(f"rs-keylights: no tone matches '{text}'; 'rs-keylights tones' lists them", file=sys.stderr)
    else:
        print(f"'{text}' matches {len(found)} tones; say which:", file=sys.stderr)
        for t in found:
            print(f"  {t.number:03d}  {t.name}", file=sys.stderr)
    return None


def run_play(args: argparse.Namespace) -> int:
    choice = sound_choice(args, not args.silent, "plays sound: leave out --silent")
    if choice is None:
        return 1
    refs = find_song(args)
    if refs is None:
        return 1
    chosen: list[ArrangementRef] = []
    for wanted in args.parts or [None]:
        ref = choose_part(refs, wanted)
        if ref is None:
            parts = ", ".join(r.part for r in refs if r.part not in NO_NOTES)
            print(f"rs-keylights: no part '{wanted}'; there are {parts}", file=sys.stderr)
            return 1
        if ref not in chosen:
            chosen.append(ref)
    names = [ref.part for ref in chosen]
    unknown = sorted(choice.parts - set(names) - {ref.name.lower() for ref in chosen})
    if unknown:
        print(f"rs-keylights: {unknown[0]}= is not one of the parts playing ({', '.join(names)})", file=sys.stderr)
        return 1
    counts = lights_for(args.lights, names)
    if counts is None:
        return 1
    if not args.silent and args.channel in KEYBOARD_CHANNELS:
        print(f"rs-keylights: channel {args.channel} is for the sound of these parts; light another one", file=sys.stderr)
        return 1

    parts = [Part(ref, ref.load(), counts.get(ref.part, 0)) for ref in chosen]
    try:
        planned = plan(parts, None if args.silent else choice.voices)
    except ValueError as exc:
        print(f"rs-keylights: {exc}", file=sys.stderr)
        return 1
    print(chosen[0].title)
    for p in planned:
        lit = p.part.lights
        moved = ", an octave up" if p.shift == 12 else f", {p.shift // 12} octaves up" if p.shift else ""
        tuning = " ".join(f"{t:+d}" if t else "0" for t in p.part.arrangement.tuning)
        shows = f", {lit} {'key' if lit == 1 else 'keys'} lit" if lit else ", not lit"
        print(f"  {p.part.ref.name}: {len(p.lights)} notes, tuning {tuning}{moved}{shows}")
    others = [r.part for r in refs if r not in chosen and r.part not in NO_NOTES]
    if others:
        print(f"Other parts: {', '.join(others)}")

    keyboard = Keyboard(args.midi_port, args.channel)
    keyboard.open()
    player = player_for(planned, keyboard, lead=args.lights_early / 1000, min_period=args.fastest_flash / 1000)
    for p in planned:
        if p.voices:
            print(f"  {p.part.ref.name} sound: {p.voices.describe()}")
    print("Ctrl-C stops.")
    try:
        play(player, start=args.start, speed=args.speed)
    except KeyboardInterrupt:
        pass
    finally:
        keyboard.close()
    return 0


def _drum_kits(args: argparse.Namespace) -> list[tuple[str | None, int | None]]:
    """The keyboard's drum kits asked for: each one's name (its folder) and program; (None, None): the one it's on."""
    known: dict[str, int] = {name.title(): program for name, program in DRUM_SETS}
    if args.all_kits:
        return [(name, program) for name, program in known.items()]
    if args.kit is None:
        return [(None, None)]
    if args.kit.isdigit():
        program = int(args.kit)
        if not 0 <= program <= 127:
            raise ValueError("a kit's program is 0 to 127")
        return [(next((name for name, p in known.items() if p == program), f"kit {program}"), program)]
    found: list[tuple[str | None, int | None]] = [(name, program) for name, program in known.items()
                                                  if args.kit.casefold() in name.casefold()]
    if len(found) != 1:
        raise ValueError(f"--kit: one of {', '.join(known)} (or its program number)")
    return found


def run_sample_drums(args: argparse.Namespace) -> int:
    """The keyboard's drums recorded, a WAV file each, a kit or each of its kits (1: it couldn't)."""
    try:
        if args.list:
            for name, count in sampler.inputs():
                print(f"{name} ({count} input{'' if count == 1 else 's'})")
            return 0
        notes = [int(n) for n in args.notes.split(",")] if args.notes else sorted(sampler.GM_DRUMS)
        channels = tuple(int(c) - 1 for c in args.channels.split(",")) if args.channels else None
        if not 1 <= args.velocity <= 127 or any(not 0 <= n <= 127 for n in notes) or \
                (channels is not None and (not 1 <= len(channels) <= 2 or min(channels) < 0)):
            raise ValueError("a velocity of 1 to 127, notes of 0 to 127, one or two inputs from 1")
        kits = _drum_kits(args)
    except (ValueError, ImportError) as exc:
        print(f"rs-keylights: {exc}", file=sys.stderr)
        return 1
    base = args.output.expanduser() if args.output else Path.home() / "Music" / "Casio drums"
    keyboard = Keyboard(args.midi_port, args.channel)
    recorder = sampler.Recorder(args.input)
    drum = sampler.DRUM_CHANNEL - 1
    switched = False

    def choose(program: int) -> None:  # (a drum kit: its bank, then its program, on the drum channel)
        keyboard.send([0xB0 | drum, 0, DRUM_SET_BANK])
        keyboard.send([0xC0 | drum, program])
        time.sleep(0.3)

    try:
        keyboard.open()
        recorder.start()
        if channels is not None and max(channels) >= recorder.channels:
            raise sampler.SamplerError(f"The input has {recorder.channels} channel(s)")
        if not args.reverb:
            keyboard.send([0xB0 | drum, sampler.REVERB, 0])
        time.sleep(0.2)
        if channels is None:
            channels, _quiet = sampler.find_channels(keyboard, recorder)
            print(f"Hearing the keyboard on input{'s' if len(channels) > 1 else ''} "
                  f"{' + '.join(str(c + 1) for c in channels)}", flush=True)
        first: tuple[str | None, object] | None = None
        for name, program in kits:
            if program is not None:
                choose(program)
                switched = True
            folder = base / name if name else base
            print(f"{name or 'The kit it is on'}: recording {len(notes)} drums (keep it quiet)...", flush=True)
            samples = sampler.sample_kit(keyboard, recorder, notes, args.velocity, channels,
                                         say=lambda text: print(text, flush=True))
            written = sampler.save_kit(samples, recorder.rate, folder)
            total = sum(len(s) for s in samples.values()) / recorder.rate
            stereo = "; in stereo too, in its stereo folder" if any(s.shape[1] > 1 for s in samples.values()) else ""
            print(f"  {len(written)} samples in {folder} ({total:.1f} s in all{stereo})", flush=True)
            snare = samples.get(sampler.TEST_NOTE)
            if first is None:
                first = (name, snare)
            elif snare is not None and first[1] is not None and sampler.same_sound(first[1], snare):
                print(f"  Its snare is the {first[0]}'s: the keyboard may not have switched to it", flush=True)
    except (KeyboardError, sampler.SamplerError, OSError, ImportError) as exc:
        print(f"rs-keylights: {exc}", file=sys.stderr)
        return 1
    finally:
        try:
            if switched:  # (back on its first kit, as songs' drum parts have it)
                choose(DRUM_SETS[0][1])
            if not args.reverb:
                keyboard.send([0xB0 | drum, sampler.REVERB, sampler.REVERB_USUAL])
        except KeyboardError:
            pass
        recorder.close()
        keyboard.close()
    return 0


def run_drums(args: argparse.Namespace) -> int:
    if args.made:
        songs: dict[tuple[str, str], list[ArrangementRef]] = {}
        for ref in open_index(args).arrangements():
            songs.setdefault((ref.archive, ref.song_key), []).append(ref)
        made = sorted((refs for refs in songs.values() if drums.made_before(refs[0])), key=lambda r: r[0].sort_key)
        print(f"{len(made)} drum parts to make again")
        game = game_dir(args)
        failed = sum(_make_drums(refs, True, game) for refs in made)
        return 1 if failed else 0
    if args.song is None:
        print("rs-keylights: which song? (or --made)", file=sys.stderr)
        return 1
    refs = find_song(args)
    if refs is None:
        return 1
    return _make_drums(refs, args.again, game=game_dir(args))


def _make_drums(refs: list[ArrangementRef], again: bool, game: Path) -> int:
    """One song's drum part made (1: it failed)."""
    ref = refs[0]
    print(ref.title)
    if drums.kept(ref) is not None and not again:
        print("Its drum part is made already (--again to make it again)")
        return 0
    beats = next((a.beats for a in (r.load() for r in refs if r.part not in NO_NOTES) if a.beats), ())
    started = time.monotonic()
    try:
        hits = drums.make(ref, beats, game, say=lambda step: print(f"  {step}...", flush=True))
    except drums.DrumsError as exc:
        print(f"rs-keylights: {exc}", file=sys.stderr)
        return 1
    counts: dict[str, int] = {}
    for hit in hits:
        counts[drums.NAMES.get(hit.note, str(hit.note))] = counts.get(drums.NAMES.get(hit.note, str(hit.note)), 0) + 1
    print(f"{len(hits)} hits in {time.monotonic() - started:.0f} s: " + ", ".join(f"{n} {name}" for name, n in counts.items()))
    return 0


def run_dnafx_tone(args: argparse.Namespace) -> int:
    refs = find_song(args)
    if refs is None:
        return 1
    playable = [r for r in refs if r.part not in NO_NOTES]
    if not playable:
        print("rs-keylights: no guitar or bass parts", file=sys.stderr)
        return 1
    rig = read_rig(Path(playable[0].archive), Path(playable[0].sng).stem)
    named = next((r for r in refs if r.artist), refs[0])
    out = args.output.expanduser()
    out.mkdir(parents=True, exist_ok=True)
    done: set[str] = set()
    skipped: list[str] = []
    made: list[tuple[str, dnafxtone.Converted]] = []
    names: set[str] = set()  # (this song's presets' names: each its own; one there already is made again)
    for arrangement in rig.arrangements:
        for tone in arrangement.tones:
            if not tone.key or tone.key in done:
                continue
            done.add(tone.key)
            amp = tone.gear.get("Amp")
            if arrangement.path.lower() == "bass" or amp is None or amp.key not in dnafxtone.TWIN_AMPS:
                skipped.append(f"{tone.key} ({amp.key.split('Amp_')[-1] if amp else 'no amp'})")
                continue
            converted = dnafxtone.convert(tone)
            short = dnafxtone.short_name(tone.key, names)
            names.add(short)
            converted.preset["fileInfo"]["preset_name"] = short
            made.append((short, converted))
            path = out / f"{short}.phb"
            path.write_text(json.dumps(converted.preset, indent=4))
            print(f"{path.name}: {named.title}, {tone.key} ({arrangement.path}): "
                  f"{'faithful' if converted.faithful else 'approximate'}")
            for said, items in (("same", converted.exact), ("nearest", converted.near), ("left out", converted.dropped)):
                if items:
                    print(f"  {said}: " + "; ".join(items))
    if skipped:
        print("Not made (a bass's, or an amp the DNAfx has no twin of): " + ", ".join(skipped))
    if args.to_pedal is not None and made:
        return _to_pedal(made, args.to_pedal)
    return 0


def _to_pedal(made: list[tuple[str, dnafxtone.Converted]], first: int) -> int:
    """Presets written to the pedal from a slot on, what was in those slots saved first, each read back to check."""
    from dnafx_preset.cli import build_client, build_parser as dnafx_parser
    last = first + len(made) - 1
    if first not in dnafxtone.SONG_SLOTS or last not in dnafxtone.SONG_SLOTS:
        print(f"rs-keylights: {len(made)} presets from slot {first} need slots {first} to {last}; song presets go in "
              f"{dnafxtone.SONG_SLOTS[0]} to {dnafxtone.SONG_SLOTS[-1]} only (the others are kept)", file=sys.stderr)
        return 1
    client = build_client(dnafx_parser().parse_args(["show", "1"]))
    PedalWriter().forget()  # (song-tones writes its presets there again: what they have now isn't its)
    before = {p.slot: p for p in client.read_presets()}
    if len(before) != 200:
        print("rs-keylights: the pedal didn't send its presets: nothing written", file=sys.stderr)
        return 1
    saved = Path.home() / "Music" / "DNAfx backups" / time.strftime("%Y-%m-%d %H%M%S")
    saved.mkdir(parents=True, exist_ok=True)
    for slot in range(first, last + 1):
        (saved / f"{slot:03d}-{before[slot].name or 'unnamed'}.bin").write_bytes(before[slot].to_bytes())
    wrote = []
    for slot, (short, converted) in enumerate(made, first):
        preset = dnafxtone.pedal_preset(converted, slot, short)
        client.upload(preset)
        wrote.append(preset)
        remember_names({slot: short})
        print(f"slot {slot}: {short} (was {before[slot].name or 'unnamed'})")
    after = {p.slot: p for p in client.read_presets()}
    wrong = [p.slot for p in wrote if p.slot not in after or after[p.slot].to_bytes() != p.to_bytes()]
    print(f"Read back: {'all as written' if not wrong else f'slots {wrong} NOT as written'}; what was there is in {saved}")
    return 1 if wrong else 0


def run_pc_songs(args: argparse.Namespace) -> int:
    index = open_index(args)
    report = pcsongs.sync(index.game_dir, index, args.folders, args.dry_run, say=lambda text: print(f"  {text}"))
    would = "to make" if args.dry_run else "made"
    print(f"{len(report.made)} {would}, {report.kept} made before, {len(report.have_mac)} with a Mac archive already"
          + (f", {len(report.older)} older PC copies of a song" if report.older else "")
          + (f", {len(report.removed)} {'to remove' if args.dry_run else 'removed'}" if report.removed else ""))
    if report.apps_changed:
        print(f"{report.apps_changed} given the free AppID {pcsongs.FREE_APP}: the game doesn't list theirs")
    for failed in report.failed:
        print(f"rs-keylights: {failed}", file=sys.stderr)
    return 1 if report.failed else 0


def run_song_list_fix(args: argparse.Namespace) -> int:
    try:
        report = songlistfix.fix(game_dir(args), undo=args.undo)
    except (songlistfix.FixError, ValueError) as exc:
        print(f"rs-keylights: {exc}", file=sys.stderr)
        return 1
    where = f"{songlistfix.OVERLAY} ({report.archive})"
    if args.undo:
        print(f"The song list is the game's own again: {where}" if report.changed else "The song list wasn't changed")
    elif report.changed:
        print(f"The song list's scroll bar fixed: {where}. The game has it the next time it starts")
    else:
        print(f"The song list's scroll bar is fixed already: {where}")
    return 0


def run_midi(args: argparse.Namespace) -> int:
    refs = find_song(args)
    if refs is None:
        return 1
    playable = sorted((r for r in refs if r.part not in NO_NOTES), key=part_order)
    vocals = next((r for r in refs if r.part == "vocals"), None)
    if vocals is None and playable and not Path(args.song).expanduser().is_file():  # (a vocals part's manifest
        # may not name its song: the song's parts, then)
        vocals = next((r for r in open_index(args).of_song(playable[0]) if r.part == "vocals"), None)
    try:
        loaded = [(r, r.load()) for r in playable]
        name, data = song_export(loaded, vocals.load() if vocals is not None else None)
    except (ArchiveError, SngError, OSError, ValueError) as exc:
        print(f"rs-keylights: {exc}", file=sys.stderr)
        return 1
    out = args.output.expanduser() if args.output else Path(name)
    if out.is_dir():
        out = out / name
    out.write_bytes(data)
    print(f"{out}: {', '.join(r.name or r.part for r in playable)}" + (", vocals" if vocals else "")
          + (", drums" if drums.kept(refs[0]) else ""))
    if args.audio:
        wav = out.with_suffix(".wav")
        try:
            drums.decode(next((r for r in refs if r.artist), refs[0]), game_dir(args), wav)
        except drums.DrumsError as exc:
            print(f"rs-keylights: {exc}", file=sys.stderr)
            return 1
        print(wav)
    return 0


def find_song(args: argparse.Namespace) -> list[ArrangementRef] | None:
    path = Path(args.song).expanduser()
    if path.suffix.lower() == ".psarc" or path.is_file():
        refs = read_arrangements(path)
        if not refs:
            print(f"rs-keylights: {path.name} has no Mac arrangements", file=sys.stderr)
            return None
        return refs

    matches = open_index(args).search(args.song)
    archives: dict[str, list[ArrangementRef]] = {}
    for ref in matches:
        archives.setdefault(ref.archive, []).append(ref)
    if not archives:
        print(f"rs-keylights: no song matches '{args.song}'", file=sys.stderr)
        return None
    if len(archives) > 1:
        print(f"'{args.song}' matches {len(archives)} songs; say which (part of the file name works too):", file=sys.stderr)
        for refs in archives.values():
            named = max(refs, key=lambda r: bool(r.artist))  # some custom songs leave names out of a manifest
            print(f"  {named.title}  ({Path(named.archive).name})", file=sys.stderr)
        return None
    return next(iter(archives.values()))


def choose_part(refs: list[ArrangementRef], wanted: str | None) -> ArrangementRef | None:
    playable = [r for r in refs if r.part not in NO_NOTES]
    if wanted:
        wanted = wanted.casefold()
        return next((r for r in playable if wanted in (r.part, r.name.casefold())), None)
    for part in PART_ORDER:
        for ref in playable:
            if ref.part == part:
                return ref
    return playable[0] if playable else None


if __name__ == "__main__":
    raise SystemExit(main())
