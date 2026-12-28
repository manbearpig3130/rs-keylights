# rs-keylights' mod in the game

A mod for [RS Re-ARMed](https://github.com/bbelgg/rs-rearmed), and rs-keylights' link to the game: it says where the
song is and what's on screen, mixes a split song's parts into the game's own song, puts RS-KEYLIGHTS in the pause menu,
and drives Riff Repeater, the menus and the volumes for the Launchkey and the page.

Its file is `rs-keylights.so` (Linux) or `rs-keylights.dylib` (the Mac). It was **riffloop**, in a repository of its own (rearmed-sidekicks), after the first thing it did. Its socket, port,
`RS_RIFFLOOP_…` settings and answers keep that name, so an rs-keylights and a mod of different ages still work together.

## Install

With the game closed:

```sh
make install
```

It builds the mod and copies it into RS Re-ARMed's mods folder, taking riffloop out: `~/.local/share/rs-rearmed/mods/`
on Linux (the home `RS_NATIVE_HOME`, else `$XDG_DATA_HOME/rs-rearmed`), `~/Library/Application Support/RS Re-ARMed/mods/`
on the Mac (its `live/` folder with rearmed-sidekicks' loader there, which then loads it again as it changes). `MODS=`
is another folder. If riffloop is put back beside it, the mod keeps off and says so in the game's log, so the two never
run together. It keeps no settings of its own: those are rs-keylights' and the game's. `make uninstall` takes it out.

Its name is set in one place, at the top of the `Makefile`.

## Riff Repeater's loop

The mod makes a range of your own, to the millisecond, a phrase of its own for Riff Repeater to loop: the
part of a solo you're learning that starts halfway through one phrase and ends in the next. Riff Repeater loops
the phrases picked in its menu, from the first one's start to the last one's end, as the song's table of its
phrases has them when they're picked. While a range is set, the mod changes that table: the phrase the range
starts in now starts there (the phrase before ends there, so nothing's lost), and the phrase it ends in ends
there (the next starts there). A range inside one phrase becomes that phrase, just it.

1. Set the range (rs-keylights: its Launchkey's A and B, following the game).
2. Open Riff Repeater: its phrase (or phrases) is between the song's usual ones, as long as the range, and
   already picked (the mod sets Riff Repeater's picked phrases as its menu does). Not picked, drag the
   start and end to it: they snap to its odd places.
3. Play: Riff Repeater does the rest, its count-in, rewind, Accelerator and Leveller as ever.

Moving the range, pick it again: Riff Repeater keeps the times it was given as they're picked. Turned off, or
another song playing, the song's phrases are put back as they were. While a range is set, the song's phrase
boundaries are moved in normal play too (where dynamic difficulty steps, say).

It needs nothing of the game but the `rr_speed_ratio` and `game_frame` hook points, which every RS Re-ARMed with
mods (1.2.0 and later) has: it finds the song from the playback controller the game hands Riff Repeater's speed
function (the song at `+0x90`, its phrases as played at `+0x1c0`, 0x58-byte records with their start and end at
`+0x24` and `+0x28`), or, before Riff Repeater has asked in a song, from the one it finds in the game's memory, so
its menu opens on the range the first time too; it changes the table on the game's thread.

rs-keylights sets the range from its Launchkey's A-B loop
while it follows the game. Anything else can: one command a UDP datagram to `127.0.0.1:9939`
(`RS_RIFFLOOP_PORT`), answered with the state; on Linux a unix datagram ([On Linux](#on-linux)).

| Command | |
| --- | --- |
| `loop A B` | the range, from A to B (seconds, A before B) |
| `off` | none: the song's phrases as they were |
| `speed P` | Riff Repeater's speed, P percent (its Accelerator's start, and where it is) |
| `accel on`, `accel off` | its Accelerator: a little faster each time through |
| `passes N` | times through before each speed-up |
| `pause` | the song paused, as the game pauses it when it loses focus (sent whatever the screen: the game's screens take it or not) |
| `resume` | the song going on, as Escape does on its pause screen (on that screen only) |
| `riff` | Riff Repeater's settings opened over the song, as the game's own Riff Repeater key opens them (on a song's screen only): with a range set, once it's phrases of its own and picked, so its menu opens on them for its Start |
| `key K` | a key typed, as on the computer's keyboard: `up`, `down`, `left`, `right`, `enter`, `escape`, `pageup` or `pagedown` (one a frame or two, 64 at most waiting) |
| `songs` | Learn a Song's song list, while it shows: the highlighted song (`songs row=12 of=2057 key=3DooAway`: its row, how many, and its key, the song's) or `songs -` |
| `songs list FROM N` | its songs' keys, in its order, from row `FROM` |
| `focus KEY` | that song highlighted, as the list's own moves do (its tick too) |
| `music V` | the game's Music volume (its mixer's: the song), V from 0 to 100, at once. The state has it as `music=80`, whoever set it (`music=-`: not known yet; the answer after has it). It is the mixer's own setting (the profile's `MusicVolume` option, set with the game's setter, so the game applies it to its sound itself and keeps it with the profile) |
| `guitar G B` | the game's Guitar and Bass volumes, G and B from 0 to 100, set as `music` sets the Music's (the profile's `GuitarVolume` and `BassVolume`): how loud your own guitar or bass is with the game's tones. The state has them as `guitar=80,100` |
| `status` | nothing changed |
| `time` | just where the song is and which arrangement plays, for following it closely (asked many times a second, nothing else done or read): `time t=13.2040 screen=LearnASong_Game arr=amonamarthwayofvikings_lead` (the arrangement as its `.sng` is named: the playback's own copy of it), `t=-` and `arr=-` without a song's playback seen |
| `notes N` | the player's note counts, as the game has them (its note statistics, found by their class while a song's screen shows, read every frame), and each change from the one numbered `N` with the song's time then: `notes run=2 next=58 hits=41 misses=6 streak=12 best=20 arr=amontwil_lead 56:2:93.412:40:6 57:2:93.571:41:6` (each change: its number, run, the song's time, hits and misses). A run is a play of the song from its start: a new one when the song starts again, its counts from 0. The last 4096 changes are kept; ask from `next`. `hits=-1` and the rest: no statistics now (the song left). rs-keylights matches them to the chart's notes: what you hit and missed |
| `kmix ID,PERCENT,MUTED,LABEL,LIGHTS,KIND,COLUMN;...` | the MIXER's rows (below): each column's ID, its value (0 to 100), whether it's muted (1 or 0), its label, its lit keys (1 or 0; -1: no pad for them), its kind, which gives its colour (`lead`, `rhythm`, `bass`, `drums`, `keys`, `music`, `all`; `drums:make` or `drums:42%`: a drum part not made yet, or being made; `stem:bass`, `stem:guitar`, with `:wait` or `:off` after: the game's song's parts, from Song Stems), and its column: 0–7 on the tone mixer page, 8–15 on the stem mixer page (-1: not shown; without it, the column comes from the kind) |
| `kpage P` | the MIXER on its page `P`, `parts` (the tone mixer) or `stems` (the stem mixer), as the Launchkey's mixer went to it: shown if it's open |
| `ktones ID,LABEL,VALUE,KIND,FOLLOW,COLUMN,PAGE;...` | the TONES screen's columns: each one's ID, its label, the tone it shows (`NUMBER|GROUP|NAME`), its kind (its colour), whether it follows the song's tone changes (1, 0; -1: none), its column (0–6) and the knobs' page (0 tone, 1 palm mutes, 2 harmonics) |
| `kmixed` | what was done on those screens since it was last asked: `kmixed a0=55.5 keys=mute a1=tone:2` (a fader moved; a pad pressed: `mute`, `lights`, `follow`; the MIXER's page turned: `page=stems`; TONES' page: `field=1`; a TONES column's ▲ ▼: `tone:N`, steps added up) |
| `kparts PATH` | the song's parts from rs-keylights (its stems: drums, bass, guitar, vocals, keys; split there with BS-RoFormer SW or Demucs), mixed into the game's own song as it plays, each at a level of its own: `PATH` their file (below), mapped; `kparts off`: none. The state has `parts=ID:N`: the song's file ID mapped (0: none) and the blocks of it mixed so far |
| `kgains S W1 ... WN` | the weights they're mixed at: the song's (`S`), then each part's in the file's order (rs-keylights' stem mixer's: its Other, the song less the parts, at the song's level, each part at its own level less that). The mix moves to new weights over 50 ms |
| `objs C` | (to find things out) where the game's objects of class C are (its table's address in the image, hex), and the playback controller: `objs ctl=0x... 0x...` |

Riff Repeater's picked phrases and settings are set with the game's own setters (on the game's thread), as
its menu sets them.

The song's parts are mixed on the `ak_src_submit` hook point (RS Re-ARMed 1.12 and later; the loader passes it on),
the one rearmed-mods' Song Stems uses: every block a Wwise source decodes passes it with the source's file ID and the
block's position, and a block of the song's file is mixed there, before the game's speed change and mixer, so Riff
Repeater, its rewinds and the volume sliders work on the result. The parts' file (rs-keylights writes it): `RSKPARTS`,
then little-endian u32s: version (1), the song's `.wem` file ID, its rate, its channels (1 or 2), its frames and the
parts (1 to 6); their names from offset 32 (4 bytes each); from offset 64 the samples, 16-bit, a frame at a time,
each part's channels in turn. Frame N is frame N of the song as the game decodes it. The audio thread takes no lock.

```sh
echo "loop 61.5 68.25" | nc -u -w1 127.0.0.1 9939
# riffloop hook=1 riff=1 loop=61.500,68.250 ctl=1 t=64.210 phrases=5-6 speed=-1 accel=-1 passes=-1 screen=LearnASong_Game
```

`hook=0` means the game hasn't the hook points it needs, `riff` whether the range is phrases of their own now
(`phrases`: which, counting from 1), `loop=-` no range, and `t` where the game's song is, exactly, paused and stepped through too (`from=riff`: Riff Repeater's; `from=scan`:
outside Riff Repeater nothing hooked is handed the song's playback, so the mod looks for it in the game's memory by
its class, a page in memory at a time, while a song's screen shows; `ctl=0`: no song seen
yet), and `screen` the game's screen (`-`: none yet; `keys`: how many keys are waiting to be typed): playing a song, one ending `_Game` (`LearnASong_Game`,
`NonStopPlay_Game`...), paused, one ending `_Pause`. What it does goes to the game's log (`logs/last-run.log`, lines starting with its name).

## RS-KEYLIGHTS in the pause menu

the mod adds an **RS-KEYLIGHTS** row to Learn a Song's pause menu, below its mixer, with screens of its own for
rs-keylights, which sends their rows and asks what was done there:

- **MIDI MIXER** (screen `RSKeylights_Mixer`; "the MIXER" below): laid out as the Launchkey's mixer page, a column for each row of `kmix`
  (the song's parts, the game's Music, the Launchkey keys, all), each with a fader and two pads (mute, lit keys). It's
  a movie of our own (`movies/rskeys_mixer`), drawn with the game's slider images: ← → pick a column, ↑ ↓ move its
  fader 5%, Return and Space press its pads, and the mouse drags and clicks. What's done there is in the next
  `kmixed`. It has two pages, as the Launchkey's mixer has: the tone mixer's and the stem mixer's (the game's song's
  bass and guitar, its Music, and a MASTER fader for the bass and guitar together), turned by ▲ and ▼ at its top right, or Page Up and Page Down.
- **STEM MIXER** (`RSKeylights_Stems`): the MIDI MIXER, opened on its stem mixer page.
- **TONES** (`RSKeylights_Tones`): the same movie, on its tones page: a column for each row of `ktones`, laid out
  as the Launchkey's knobs; ↑ ↓ (or a column's ▲ ▼) step its tone, Space (or its pad below) whether it follows the
  song's tone changes, and its ▲ at the top right (Page Up) the knobs' page, beside three squares showing which.

They're entries added to the game's menu data in memory as it starts (nothing in its files changes), of the game's
generic button list class, `MenuButtonsList`, which no game menu uses: the mod takes its input slot for the mouse
on the MIXER and TONES. The keys are taken from the `input_sink` hook point, before the game: the movies keep them, so
the screens' own input never sees them, and the mod hands them to the movie.

The MIXER's movie is made from the player's own game, so nothing of the game's is in this repository: run
`python3 movies/build.py` (it needs [JPEXS FFDec](https://github.com/jindrapetrik/jpexs-decompiler)'s
`ffdec-cli.jar` and Java). It takes the game's `mixermenu.gfx` from `static.psarc`, puts our scene and functions in it,
and writes `rs-keylights/rskeys_mixer.gfx` in the game folder. The game only opens its own movies' names, so the
MIXER's entry names an unused one (`LAS_SongOptionsPhraseSelect`), and the mod's `frontend_open_file` hook serves
ours in its place.

## On Linux

The edition refuses the game, and its mods, any socket but a unix one (loopback IP too), so there the mod listens on
a unix datagram socket, `<home>/riffloop.sock` (`RS_RIFFLOOP_SOCKET` for another path, under 108 bytes). A client
binds a name of its own and connects; the commands and answers are the same:

```sh
python3 -c 'import os,socket,sys; s=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM); s.bind(""); s.settimeout(1)
s.connect(os.path.expanduser("~/.local/share/rs-rearmed/riffloop.sock")); s.send(sys.argv[1].encode()); print(s.recv(4096).decode())' time
```

A socket left there by a run before is replaced as it starts, and an answer that doesn't fit in a client's queue is
dropped (as a UDP one would be). The game's memory is read with `process_vm_readv` and its regions from
`/proc/self/maps` (`linux/mach_compat.h`, from rearmed-mods' Linux compat), so the searches work as on the Mac.

Start rs-keylights from a terminal, a menu entry or a user service, never from the game: a program the game starts has
the game's filter, and rs-keylights' page and the split server would be refused.

`linux/mach_compat.h` is under rearmed-mods' licence (MIT, `linux/LICENSE`).

## Test

`make test` loads the mod in a stand-in for the game (`tests/host.c`), which has the runtime's hook functions, by name
and (built with `BY_ADDRESS`) by address only, and calls its hooks as the game would, with a stand-in song and commands
sent as rs-keylights sends them. `tests/install.sh` then checks the install: riffloop taken out, other mods left, and
the mod keeping off with riffloop there.
