// riffloop: an RS Re-ARMed mod that makes a range of your own, to the millisecond, a phrase of its own for Riff
// Repeater to loop: rs-keylights' A-B loop (set on its Launchkey), or anything else that sends it one.
//
// Riff Repeater loops the phrases picked in its menu, from the first one's start to the last one's end, as the
// song's table of its phrases (as played) has them when they're picked. While a range is set, that table has it as
// phrases of their own: the phrase it starts in starts at its start (the phrase before ending there, so nothing's
// lost), and the phrase it ends in ends at its end (the next starting there). Picked in Riff Repeater, it loops just
// that, the game doing the rest (its count-in, rewind, Accelerator and Leveller); the table's put back as it was
// once the range is off, or another song plays. Riff Repeater keeps the times it was given as they're picked:
// moving the range, pick it again. Made, its phrases are what Riff Repeater has picked (its own settings, as its
// menu sets them), so its menu opens on them.
//
// The song is found from the song's playback controller, seen as the game asks for Riff Repeater's speed (the
// rr_speed_ratio hook point), or before that (Riff Repeater not open yet in this song) one found in the game's memory
// by its class, so its menu opens on the range the first time too; its table is changed on the game's thread
// (game_frame), so any RS Re-ARMed with mods (1.2.0 and later) will do.
//
// Set over UDP on 127.0.0.1, port 9939 (RS_RIFFLOOP_PORT), a command a datagram:
//   loop A B   the range, from A to B (seconds into the song, A before B)
//   off        none: the song's phrases as they were
//   speed P    Riff Repeater's speed, P percent (its Accelerator's start, and where it is; its menu open, its
//              Speed slider moves with it: its handle to 100% at most, its number past it)
//   accel on   its Accelerator on (or off): a little faster each time through
//   passes N   times through before each speed-up
//   pause      the song paused, as the game pauses it when it loses focus (whatever the screen: the game's own
//              screens take it or not)
//   resume     the song going on, as Escape does on its pause screen (on that screen only)
//   kmix ROWS  RS-Keylights' TONE MIXER's rows (its menu in the game, from Learn a Song's pause menu):
//              ID,PERCENT,MUTED,LABEL each (MUTED 0 or 1), separated by ";" (rs-keylights' volumes and mutes): a
//              slider each, moved to its value while it shows, its label saying MUTED; Return on one turns its
//              mute over (the key: a click or a drag isn't)
//   ktones ROWS  its TONES' rows: ID,LABEL,VALUE each (VALUE: the tone it plays, as shown), separated by ";"
//   kmixed     what was done in the TONE MIXER or TONES since it was last asked: "kmixed ID=PERCENT ... ID=mute ...", a
//              slider moved, or Return on a slider (its mute, for rs-keylights to turn over), or Left or Right
//              on a TONES row ("ID=tone:-1", "ID=tone:1": its tone a step back or on)
//   riff       Riff Repeater's settings opened over the song, as the game's own Riff Repeater key opens them (on a
//              song's screen only): with a range set, once it's phrases of its own and picked (RIFF_WAIT frames at
//              most), so its menu opens on them, for its Start
//   key K      a key typed, as on the computer's keyboard: up, down, left, right, enter, escape, pageup or
//              pagedown (each one
//              pressed for a frame, then let go; KEYS_WAITING at most waiting)
//   music V    the game's Music volume (its mixer's: the song), V from 0 to 100, at once: the mixer's own setting,
//              as its menu sets it (the menu, open, moves its slider; kept with the profile)
//   status     nothing changed
//   time       just where the song is (asked many times a second, following it closely: nothing else done or
//              read), and its arrangement playing (its .sng's name): "time t=13.2040 screen=LearnASong_Game
//              arr=amonamarthwayofvikings_lead", t=- and arr=- without a song's playback seen (as status')
//   notes N    the player's note counts as the game has them, and their changes from the one numbered N, each with
//              the song's time then (from the game's note statistics, read each frame): "notes run=R next=S hits=H
//              misses=M streak=K best=B arr=NAME N:R:T:H:M ...", each change's run R; run the song's run now (a new one each time
//              the song starts again: its counts from 0; 0, none yet), next the number to ask from next; hits and
//              the rest -1 without statistics now (the song left)
//   songs      Learn a Song's song list (on its screen): "songs row=I of=N key=K", the highlighted song (its row,
//              from 0, of how many, and its key: the song's, e.g. 3DooAway), "songs -" without it; songs list
//              FROM N, its keys from row FROM: "songs of=N K1 K2..."
//   focus K    the song with key K highlighted in it, as its own moves do (with its tick)
//   probe      (to find things out) the playback controller's floats from PROBE_FROM to PROBE_TO, instead of
//              the state: "probe ctl=1 0x400=12.5 0x404=..." (ctl=0: none)
//   ui         (to find things out) where the game's UI, its screen and the menu taking UI events are: "ui
//              at=0x... screen=0x... menu=0x..."
//   ints LO HI (to find things out) the game's memory searched for whole numbers from LO to HI: "ints N" found;
//   ints +D    then those changed by D since (D may be 0 or less): "ints N" left; ints more, ints less: up, or
//              down, by 1 to 3;
//   ints list  up to 40 of them: "ints 0x...=V ..."
//   dbls LO HI as ints LO HI, for whole numbers held as doubles (ActionScript's numbers), narrowed as above
//   refs L H   (to find things out) where memory has pointers from L to H (hex): "refs slide=0x... 0xAT>0xTO ..."
//   objs C     (to find things out) where the game's objects of class C are (its table's address, as the image has
//              it, hex), and the song's playback controller: "objs ctl=0x... 0xAT ..." (MOST_REFS at most)
//   peek A N   (to find things out) N bytes (PEEK_MOST at most) of the game's memory from address A (hex), in
//              hex: "peek 00ff..." ("peek error": not there)
// Each is answered, to the sender, with the state: "riffloop hook=1 riff=1 loop=12.500,20.250 ctl=1 t=13.204
// phrases=5-6 ... screen=LearnASong_Game", hook=0 meaning the game hasn't the hook points it needs (not an RS
// Re-ARMed with mods), speed Riff Repeater's as the game has it (whoever set it; -1: not known), riff whether the range is phrases of its own now (phrases: which, from 1), loop "-" without a
// range, t where the song is (ctl=0: no song seen yet; from: Riff Repeater's controller, or one found in the game's
// memory outside it), and screen the game's screen ("-": none yet): a song playing,
// "..._Game" (LearnASong_Game, NonStopPlay_Game...), paused, "..._Pause"; keys how many keys are waiting to be
// typed; and music the game's Music volume as it is (0 to 100, whoever set it; "-": not known yet, the answer
// after has it). What it does goes to the game's log (logs/last-run.log).
#include <arpa/inet.h>
#include <ctype.h>
#include <math.h>
#include <dlfcn.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "rearmed_loader.h"

#define LOG_PREFIX "[riffloop] "
#define DEFAULT_PORT 9939
#define GAME_FRAME 0x10017a020  // the hook points' addresses in the macOS game, for builds that find them so
#define RR_SPEED_RATIO 0x1002ddd70  // (rc_hook_add; later ones by name too)
// Where the game asks for Riff Repeater's speed with the song's playback controller in rbx: its two calls' return
// addresses
#define SPEED_FROM_RESTART 0x10043651a
#define SPEED_FROM_SPEED 0x1004368bb
#define SONG_TIME 0x4dc  // the controller's: where the song is (seconds)
#define SONG 0x90        // and its song (its arrangement, as played):
#define PHRASES 0x1c0    // its phrases (iterations), a vector of PHRASE_SIZE records,
#define PHRASE_SIZE 0x58
#define PHRASE_START 0x24  // each one's start
#define PHRASE_END 0x28    // and end (seconds)
#define MOST_PHRASES 4000  // (more: it isn't one)
// Riff Repeater's picked phrases: the game's settings (the game's +0x28, then +0x20), set for a player (the
// controller's) by its menu's setters (settings, player, phrase: from 0)
#define GAME 0x1018e2410
#define GAME_DATA 0x28
#define DATA_SETTINGS 0x20
#define PLAYER 0xc
#define PICK_FIRST 0x1002b93d0
#define PICK_LAST 0x1002b94d0
#define RIFF_SPEED 0x1002b8c30     // (settings, player) -> float percent: where its speed is
#define SET_SPEED 0x1002b8a40     // (settings, player, float percent): its Accelerator's start and where it is
#define ACCELERATOR 0x1002b8900      // (settings, player, bool *on) -> bool it has it: its Accelerator (its menu's switch,
// Riff_Accelerator_SpeedUp: Riff_Accelerator_Enabled is the game's own, worked out as Riff Repeater starts)
#define SET_ACCELERATOR 0x1002b8990  // (settings, player, bool)
#define SET_PASSES 0x1002b8f30    // (settings, player, int): times through before each speed-up
// The game's screens: its UI (a global), the screen it's on (+0x48) and that one's name (a string at +0xe0, there
// while its +0xf8 is its +0xf0, else a pointer to it there), and the menu taking UI events (+0x40)
#define UI 0x1018ef7c8
#define UI_SCREEN 0x48
#define UI_MENU 0x40
#define SCREEN_NAME 0xe0
#define SCREEN_NAME_END 0xf8
#define SCREEN_NAME_INSIDE 0xf0
#define UI_ACCEPTS 0x1003151a0  // (menu): whether it takes UI events
#define UI_EVENT 0x100314f70    // (menu, event, 0): one, as the game's sent on losing focus: PAUSE_EVENT
#define PAUSE_EVENT 0x98
#define RIFF_EVENT 0x87  // the game's Riff Repeater key (its RiffRepeaterOptions, 135): its settings over the song, paused
#define RIFF_WAIT 30     // frames a riff command waits for the range to be made (the song not known yet: it opens anyway)
#define INPUT_SINK 0x100ba1190  // (code: KEY_DOWN or KEY_UP, the macOS key code, its character): a key, as typed
#define FRONTEND_OPEN_FILE 0x1003c7810  // (DataStream **out, const char *path) -> out: a game file, through its VFS
#define MOVIE_DIR "rs-keylights"  // in the game folder: our menus' movies, opened for gfxassets/views/<name>.gfx
#define KEY_DOWN 1
#define KEY_UP 2
#define MAC_KEY_LEFT 123  // (macOS key codes: the arrows, Return and the keypad's Enter)
#define MAC_KEY_RIGHT 124
#define MAC_KEY_RETURN 36
#define MAC_KEY_ENTER 76
#define RETURN_FRAMES 6  // frames after Return goes down that a list's press is its (a click is a press too)
static unsigned g_frames, g_return_frame;  // (the game's thread) frames gone, and the one Return last went down in
static int g_return_down;  // (the game's thread) Return down, its press not taken yet
// The game's mixer: its levels are options of the player's profile (0 to 100), as its mixer menu sets them: one
// changed, the game applies them all to its sound itself (and its menu, open, shows it), and saves them with the profile
#define AK_READY 0x10195eac8      // a bool: Wwise has started
#define OPTION_FLOAT 0x1001c1540  // (player, name, float *value) -> bool: a profile's option, a number
#define SET_OPTION_FLOAT 0x1001c1bd0  // (player, name, float value): set, and said to those listening if it changed
#define MIXER_PLAYER 0            // (the player whose mixer the game applies)
#define MUSIC "MusicVolume"       // the mixer's Music volume
#define KEYS_WAITING 64
static const struct {
    const char *name;
    int code, character;  // (the macOS key code, and the character typing it gives)
} KEYS[] = {{"up", 126, 0xf700},   {"down", 125, 0xf701},  {"left", 123, 0xf702},
            {"right", 124, 0xf703}, {"enter", 36, 0x0d},    {"escape", 53, 0x1b},
            {"pageup", 116, 0xf72c}, {"pagedown", 121, 0xf72d}};
enum { ESCAPE = 5 };

// The head of the runtime's rc_ctx (runtime/rc.h): the guest's registers, rax rcx rdx rbx rsp rbp rsi rdi ...
typedef struct {
    uint64_t r[16];
} guest_regs;
enum { RDX = 2, RBX = 3, RSP = 4, RSI = 6, RDI = 7 };
typedef int (*pre_fn)(void *c, void *user);
typedef void (*post_fn)(void *c, void *user);
typedef int (*hook_add_name_fn)(const char *name, pre_fn pre, post_fn post, void *user);
typedef int (*hook_add_fn)(uint64_t vmaddr, pre_fn pre, post_fn post, void *user);

static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static int g_on;                 // a range set
static float g_a, g_b;           // it
static int g_hooked;             // the hook points it needs, hooked
static uint64_t g_slide;         // the runtime's rc_slide: the image's addresses to the host's
static uintptr_t g_controller;   // the playback controller, as Riff Repeater's speed was last asked for,
static uint64_t g_controller_class;  // and its first 8 bytes then (its class: not read once it's something else)
// The song whose table has the range as phrases of their own, while it's still that song (its class), the range
// it has, which phrases (from 0), and the times changed, with what they were
static uintptr_t g_song;
static uint64_t g_song_class;
static float g_made_a, g_made_b;
static int g_first = -1, g_last = -1;
static struct {
    float *at, was;
} g_changed[4];
static int g_changes;
static int g_to_pick;  // made: the phrases to be picked (on the game's thread, unlocked)
// Riff Repeater's settings to set (on the game's thread, unlocked), and as last set (-1: not)
static float g_speed = -1.0f;
static int g_accelerator = -1, g_passes = -1, g_to_set;
static int g_accelerator_now = -1;  // its Accelerator as the game has it (-1: not known)
static float g_speed_now = -1.0f;  // Riff Repeater's speed as the game has it (read when asked for, as its music)
typedef uint64_t (*call_guest_fn)(uint64_t fn, const uint64_t *ints, int nint, const uint64_t *dbls, int ndbl,
                                  uint64_t *xmm0);
static call_guest_fn g_call_guest;  // the runtime's rc_call_guest
static char g_screen[64];  // the game's screen, as it was last frame ("": none yet)
static int g_to_pause, g_to_resume;  // asked for (on the game's thread, unlocked)
static int g_to_riff, g_riff_waited;  // Riff Repeater asked to open, and for how many frames it's waited
static int g_keys[KEYS_WAITING], g_keys_waiting;  // keys to type (KEYS' indices), the first next
static int g_key_down = -1;  // a key pressed last frame (on the game's thread): let go this one
// The game's Music volume: as last read (-1: not yet, or it can't be), to be set (-1: not), and asked for (read on
// the game's thread, only then: nothing's asked of Wwise while nobody asks)
static float g_music = -1.0f, g_music_to = -1.0f;
static int g_music_asked;

static int speed_pre(void *c, void *user) {
    (void)user;
    guest_regs *g = c;
    uint64_t back = *(uint64_t *)(uintptr_t)g->r[RSP] - g_slide;  // (the return address, as the image has it)
    if (back != SPEED_FROM_RESTART && back != SPEED_FROM_SPEED)
        return 0;
    pthread_mutex_lock(&g_lock);
    if (g->r[RBX] != g_controller) {
        g_controller = g->r[RBX];
        g_controller_class = *(uint64_t *)g_controller;
    }
    pthread_mutex_unlock(&g_lock);
    return 0;
}

// (Locked.) The controller, while it's still one; 0 if there's none
static uintptr_t controller(void) {
    return g_controller && *(uint64_t *)g_controller == g_controller_class ? g_controller : 0;
}

// Outside Riff Repeater nothing hooked is handed the song's playback controller: it's looked for in the game's
// memory instead (as soon as a song's screen shows without one: looked at every SCAN_LOOK seconds), first where the
// last was (the game makes the next one near it: found in milliseconds), then everywhere, by its class: the tables of the
// three kinds there are (as the image has them; a controller let go has its base's, so one of these is one in use)
static const uint64_t PLAYBACK_CLASSES[] = {0x101800980, 0x101808448, 0x1017fef30};
#define CLASSES (sizeof PLAYBACK_CLASSES / sizeof PLAYBACK_CLASSES[0])
#define SCAN_LOOK 0.1  // seconds between looks at whether one's wanted
#define SCAN_AGAIN 1  // seconds before another search, one finding none (on the same screen: at a song's start,
// before its playback's made, one finds none; the next, a second on, finds it)
static mach_vm_address_t g_near_from, g_near_to;  // (the memory region the last one was found in)
#define SCAN_CHUNK ((size_t)4 << 20)
static uintptr_t g_found;  // the one found, while it's still one (its class)
static uint64_t g_found_class;
static int g_scans;  // searches made

static uintptr_t found(void) {  // (locked)
    return g_found && *(uint64_t *)g_found == g_found_class ? g_found : 0;
}

// (Locked.) The song's playback: Riff Repeater's controller, else one found; 0 if there's none
static uintptr_t playback(void) {
    uintptr_t ctl = controller();
    return ctl ? ctl : found();
}

// Memory read without touching it (an address gone, or never there, is just that): 1 if it was
static int peek(uintptr_t at, void *out, size_t size) {
    mach_vm_size_t got = 0;
    return mach_vm_read_overwrite(mach_task_self(), at, size, (mach_vm_address_t)(uintptr_t)out, &got) ==
               KERN_SUCCESS && got == size;
}

// Whether what's at an address has a controller's song (with a table of phrases) and a time
static int looks_like_playback(uintptr_t at) {
    uintptr_t song = 0, phrases[2];
    float t;
    if (!peek(at + SONG, &song, sizeof song) || !song || !peek(song + PHRASES, phrases, sizeof phrases) ||
        !peek(at + SONG_TIME, &t, sizeof t))
        return 0;
    size_t bytes = phrases[1] - phrases[0];
    return phrases[0] && phrases[1] > phrases[0] && bytes % PHRASE_SIZE == 0 && bytes / PHRASE_SIZE <= MOST_PHRASES &&
           t > -60.0f && t < 36000.0f;
}

// Each page of the game's writable memory in use (resident: the rest isn't touched), copied, to a function (its
// address, the copy, the page's size, and what it's given); it returns nonzero to stop. 0, or -1 if it can't
typedef int (*page_fn)(uintptr_t at, const uint64_t *page, size_t size, void *user);

static int each_page_in(mach_vm_address_t lo, mach_vm_address_t hi, page_fn fn, void *user);

static int each_page(page_fn fn, void *user) {
    return each_page_in(0, (mach_vm_address_t)-1, fn, user);
}

// The pages of the regions from lo up to hi (each_page's, for part of the memory)
static int each_page_in(mach_vm_address_t lo, mach_vm_address_t hi, page_fn fn, void *user) {
    size_t page = vm_page_size;
    uint64_t *copy = mmap(NULL, page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    char *resident = malloc(SCAN_CHUNK / page);
    int stopped = 0;
    if (copy == MAP_FAILED || !resident) {
        free(resident);
        return copy == MAP_FAILED ? -1 : (munmap(copy, page), -1);
    }
    mach_vm_address_t region = lo;
    mach_vm_size_t size = 0;
    for (; !stopped && region < hi; region += size) {
        vm_region_extended_info_data_t info;
        mach_msg_type_number_t count = VM_REGION_EXTENDED_INFO_COUNT;
        mach_port_t object;
        if (mach_vm_region(mach_task_self(), &region, &size, VM_REGION_EXTENDED_INFO, (vm_region_info_t)&info, &count,
                           &object) != KERN_SUCCESS)
            break;
        if ((info.protection & (VM_PROT_READ | VM_PROT_WRITE)) != (VM_PROT_READ | VM_PROT_WRITE) ||
            !info.pages_resident)
            continue;
        for (mach_vm_size_t from = 0; from < size && !stopped; from += SCAN_CHUNK) {
            size_t n = size - from < SCAN_CHUNK ? (size_t)(size - from) : SCAN_CHUNK;
            if (mincore((void *)(uintptr_t)(region + from), n, resident) != 0)
                continue;
            for (size_t p = 0; p < n / page && !stopped; p++) {
                uintptr_t at = (uintptr_t)(region + from + p * page);
                if (at != (uintptr_t)copy && resident[p] & MINCORE_INCORE && peek(at, copy, page))
                    stopped = fn(at, copy, page, user);
            }
        }
    }
    munmap(copy, page);
    free(resident);
    return 0;
}

// The game's writable memory searched for a controller in use (its class there and then too); 0 if there's none
struct playback_search {
    uint64_t want[CLASSES], class;
    uintptr_t at;
};

static int playback_in_page(uintptr_t at, const uint64_t *page, size_t size, void *user) {
    struct playback_search *search = user;
    for (size_t i = 0; i < size / 8; i++)
        for (size_t k = 0; k < CLASSES; k++)
            if (page[i] == search->want[k] && looks_like_playback(at + i * 8)) {
                search->at = at + i * 8, search->class = search->want[k];
                return 1;
            }
    return 0;
}

static uintptr_t scan(uint64_t *class) {
    struct playback_search search = {.at = 0};
    for (size_t i = 0; i < CLASSES; i++)
        search.want[i] = g_slide + PLAYBACK_CLASSES[i];
    if (g_near_to > g_near_from)  // (where the last one was, first)
        each_page_in(g_near_from, g_near_to, playback_in_page, &search);
    if (!search.at)
        each_page(playback_in_page, &search);
    *class = search.class;
    if (search.at) {  // (its region, for the next)
        mach_vm_address_t region = search.at;
        mach_vm_size_t size = 0;
        vm_region_basic_info_data_64_t info;
        mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
        mach_port_t object;
        if (mach_vm_region(mach_task_self(), &region, &size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &count,
                           &object) == KERN_SUCCESS && region <= search.at)
            g_near_from = region, g_near_to = region + size;
    }
    return search.at;
}

// (To find things out, on the listener's thread.) The game's memory searched for whole numbers (int32) from lo to
// hi, then narrowed to those changed by a step since: where something is that changes as the game's used
#define MOST_HITS ((size_t)8 << 20)
static struct hit {
    uintptr_t at;
    double was;
} *g_hits;
static size_t g_hit_count;
static int g_hit_doubles;  // the hits are doubles (whole numbers, as ActionScript has them), not int32s
struct int_search {
    double lo, hi;
};

static int ints_in_page(uintptr_t at, const uint64_t *page, size_t size, void *user) {
    struct int_search *search = user;
    if (at >= (uintptr_t)g_hits && at < (uintptr_t)(g_hits + MOST_HITS))
        return 0;  // (its own: the hits)
    const int32_t *ints = (const int32_t *)page;
    const double *doubles = (const double *)page;
    size_t width = g_hit_doubles ? 8 : 4;
    for (size_t i = 0; i < size / width; i++) {
        double v = g_hit_doubles ? doubles[i] : ints[i];
        if (v >= search->lo && v <= search->hi && v == (double)(int64_t)v) {
            if (g_hit_count == MOST_HITS)
                return 1;
            g_hits[g_hit_count].at = at + i * width, g_hits[g_hit_count].was = v;
            g_hit_count++;
        }
    }
    return 0;
}

static long search_ints(double lo, double hi) {
    if (!g_hits && !(g_hits = malloc(MOST_HITS * sizeof *g_hits)))
        return -1;
    g_hit_count = 0;
    struct int_search search = {lo, hi};
    each_page(ints_in_page, &search);
    return (long)g_hit_count;
}

static long narrow_ints(int32_t least, int32_t most) {  // (changed by least to most; a page read once for its hits)
    size_t page = vm_page_size, kept = 0;
    static int64_t copy[16384 / 8];
    uintptr_t read_page = 1;
    int readable = 0;
    for (size_t i = 0; i < g_hit_count && page <= sizeof copy; i++) {
        uintptr_t at = g_hits[i].at, its_page = at & ~(uintptr_t)(page - 1);
        if (its_page != read_page)
            read_page = its_page, readable = peek(its_page, copy, page);
        const char *in = (const char *)copy + (at - its_page);
        double now = !readable ? 0 : g_hit_doubles ? *(const double *)in : *(const int32_t *)in;
        if (readable && now - g_hits[i].was >= least && now - g_hits[i].was <= most)
            g_hits[kept].at = at, g_hits[kept].was = now, kept++;
    }
    g_hit_count = kept;
    return (long)kept;
}

static double now_seconds(void);

// The player's note counts: the game's note statistics, an object of NOTE_STATS' class with NOTE_STATS_MARKED at
// NOTE_STATS_MARK while a song's played (let go, it loses its class; as RS Companion's game_profile.json has it), its
// hits, streak, best streak, misses and miss streak int32s from NOTE_COUNTS. Found in the game's memory (as the
// playback is) while a song's screen shows, each frame's counts read on the game's thread: each change kept with the
// song's time then (NOTES_KEPT of them), for the notes command. Each one found is a run of the song (its counts from
// 0): another run
#define NOTE_STATS 0x1017f92c0
#define NOTE_STATS_MARK 0xc
#define NOTE_STATS_MARKED 111000
#define NOTE_COUNTS 0x40
enum { HITS, STREAK, BEST_STREAK = 3, MISSES, MISS_STREAK, COUNTS };
#define NOTES_KEPT 4096
#define NOTES_SAID 300  // changes in one answer, at most
static uintptr_t g_stats;  // the note statistics found, while they're still them (locked)
static mach_vm_address_t g_stats_near_from, g_stats_near_to;  // (the region they were last found in)
static unsigned g_run;  // runs found: each a new one
static struct note_change {
    unsigned run;
    float t;  // the song's time (-1: no song's playback seen)
    int32_t hits, misses;
} g_notes[NOTES_KEPT];
static unsigned g_note_count;  // changes seen (the next one's number)
static int32_t g_counts[COUNTS];  // the counts as last read (its run's), hits -1 before the first read

static int stats_alive(uintptr_t at) {
    unsigned char head[NOTE_STATS_MARK + 4];
    uint64_t class;
    int32_t mark;
    if (!at || !peek(at, head, sizeof head))
        return 0;
    memcpy(&class, head, sizeof class), memcpy(&mark, head + NOTE_STATS_MARK, sizeof mark);
    return class == g_slide + NOTE_STATS && mark == NOTE_STATS_MARKED;
}

struct stats_search {
    uint64_t want;
    uintptr_t at;  // (the last found: the newest, most likely)
    int count;
};

static int stats_in_page(uintptr_t at, const uint64_t *page, size_t size, void *user) {
    struct stats_search *search = user;
    for (size_t i = 0; i + 2 < size / 8; i++)
        if (page[i] == search->want && (int32_t)(page[i + 1] >> 32) == NOTE_STATS_MARKED)
            search->at = at + i * 8, search->count++;
    return 0;
}

// (On the looking thread.) The note statistics looked for: where they were last, then everywhere; 1 if found
static int find_stats(void) {
    struct stats_search search = {.want = g_slide + NOTE_STATS};
    double began = now_seconds();
    if (g_stats_near_to > g_stats_near_from)
        each_page_in(g_stats_near_from, g_stats_near_to, stats_in_page, &search);
    if (!search.at)
        each_page(stats_in_page, &search);
    if (!search.at)
        return 0;
    mach_vm_address_t region = search.at;
    mach_vm_size_t size = 0;
    vm_region_basic_info_data_64_t info;
    mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
    mach_port_t object;
    if (mach_vm_region(mach_task_self(), &region, &size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&info, &count,
                       &object) == KERN_SUCCESS && region <= search.at)
        g_stats_near_from = region, g_stats_near_to = region + size;
    pthread_mutex_lock(&g_lock);
    g_stats = search.at, g_run++, g_counts[HITS] = -1;
    unsigned run = g_run;
    pthread_mutex_unlock(&g_lock);
    fprintf(stderr, LOG_PREFIX "note counts found (%d there) in %.0f ms: run %u\n", search.count,
            (now_seconds() - began) * 1000, run);
    return 1;
}

// (On the game's thread, once a frame.) The counts read: a change kept, with the song's time (t)
static void read_counts(float t) {
    pthread_mutex_lock(&g_lock);
    uintptr_t stats = g_stats;
    pthread_mutex_unlock(&g_lock);
    int32_t counts[COUNTS];
    int alive = stats_alive(stats) && peek(stats + NOTE_COUNTS, counts, sizeof counts);
    pthread_mutex_lock(&g_lock);
    if (stats && stats == g_stats) {
        if (!alive)
            g_stats = 0;  // (let go: the song's left, or restarted)
        else if (counts[HITS] != g_counts[HITS] || counts[MISSES] != g_counts[MISSES]) {
            g_notes[g_note_count % NOTES_KEPT] = (struct note_change){g_run, t, counts[HITS], counts[MISSES]};
            g_note_count++;
            memcpy(g_counts, counts, sizeof counts);
        } else
            memcpy(g_counts, counts, sizeof counts);
    }
    pthread_mutex_unlock(&g_lock);
}

static int ends_with(const char *text, const char *end);
static uintptr_t song_list(void);
static int is_song_list(uintptr_t at);
static _Atomic int g_stopping;  // stopped (by the loader, to load it again): its threads end

static double now_seconds(void) {  // (seconds, steadily)
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + t.tv_nsec / 1e9;
}

static void *look_for_playback(void *arg) {
    (void)arg;
    char failed_on[sizeof g_screen] = "";  // (the screen a search found none on, and for how long it waits)
    int wait = 0, stats_wait = 0;  // (and the note counts': looks before another search, one finding none)
    while (!g_stopping) {
        usleep((useconds_t)(SCAN_LOOK * 1000000));
        pthread_mutex_lock(&g_lock);
        int wanted = !playback() && (ends_with(g_screen, "_Game") || ends_with(g_screen, "_Pause"));
        int on_list = !strcmp(g_screen, "LearnASong_Songs");
        if (strcmp(g_screen, failed_on))
            wait = 0;
        pthread_mutex_unlock(&g_lock);
        if (on_list)
            song_list();  // (found for the wheel, if it isn't already)
        pthread_mutex_lock(&g_lock);
        int counted = !g_stats && (ends_with(g_screen, "_Game") || ends_with(g_screen, "_Pause"));
        pthread_mutex_unlock(&g_lock);
        if (counted && stats_wait-- <= 0)
            stats_wait = find_stats() ? 0 : (int)(SCAN_AGAIN / SCAN_LOOK);
        if (!wanted || (wait > 0 && wait--))
            continue;
        uint64_t class = 0;
        double began = now_seconds();
        uintptr_t at = scan(&class);
        pthread_mutex_lock(&g_lock);
        g_found = at, g_found_class = class, g_scans++;
        if (!at)
            memcpy(failed_on, g_screen, sizeof failed_on), wait = (int)(SCAN_AGAIN / SCAN_LOOK);
        pthread_mutex_unlock(&g_lock);
        if (at)
            fprintf(stderr, LOG_PREFIX "the song's playback found (class %llx) in %.0f ms\n",
                    (unsigned long long)(class - g_slide), (now_seconds() - began) * 1000);
    }
    return NULL;
}

// (Locked.) A song's phrases: the first record, and how many; 0 if it hasn't a table of them that looks like one
static int phrases_of(uintptr_t song, uintptr_t *first) {
    uintptr_t begin = *(uintptr_t *)(song + PHRASES), end = *(uintptr_t *)(song + PHRASES + 8);
    if (!begin || end <= begin || (end - begin) % PHRASE_SIZE || (end - begin) / PHRASE_SIZE > MOST_PHRASES)
        return 0;
    *first = begin;
    return (int)((end - begin) / PHRASE_SIZE);
}

static float *phrase_time(uintptr_t first, int i, int field) {
    return (float *)(first + (uintptr_t)i * PHRASE_SIZE + field);
}

static void change(float *at, float to) {
    if (*at == to)
        return;
    g_changed[g_changes].at = at, g_changed[g_changes].was = *at;
    g_changes++;
    *at = to;
}

// (Locked.) The song's table as it was (while it's still that song)
static void put_back(void) {
    if (g_song && *(uint64_t *)g_song == g_song_class) {
        for (int i = g_changes - 1; i >= 0; i--)
            *g_changed[i].at = g_changed[i].was;
        if (g_first >= 0)
            fprintf(stderr, LOG_PREFIX "phrases %d-%d as they were\n", g_first + 1, g_last + 1);
    }
    g_song = 0, g_changes = 0, g_first = g_last = -1;
}

// (Locked, on the game's thread.) The range as phrases of their own in a song's table: the phrase it starts in
// starting at its start, the one before ending there; the one it ends in ending at its end, the one after
// starting there (the same one, for a range in one phrase). Times outside its phrases: left alone.
static void make(uintptr_t song) {
    g_song = song, g_song_class = *(uint64_t *)song, g_made_a = g_a, g_made_b = g_b;
    uintptr_t first;
    int count = phrases_of(song, &first), from = -1, to = -1;
    // (a range starting before the song's first phrase, or ending after its last, as one set from the song's very
    // start can: from the first one's start, to the last one's end)
    float a = g_a, b = g_b;
    if (count > 0) {
        float song_start = *phrase_time(first, 0, PHRASE_START), song_end = *phrase_time(first, count - 1, PHRASE_END);
        a = a < song_start ? song_start : a;
        b = b > song_end ? song_end : b;
    }
    for (int i = 0; i < count && a < b; i++) {
        float start = *phrase_time(first, i, PHRASE_START), end = *phrase_time(first, i, PHRASE_END);
        if (from < 0 && start <= a && a < end)
            from = i;
        if (start < b && b <= end)
            to = i;
    }
    if (from < 0 || to < from) {
        fprintf(stderr, LOG_PREFIX "%.3f-%.3f s isn't in the song's phrases\n", g_a, g_b);
        return;
    }
    if (from > 0)
        change(phrase_time(first, from - 1, PHRASE_END), a);
    change(phrase_time(first, from, PHRASE_START), a);
    change(phrase_time(first, to, PHRASE_END), b);
    if (to + 1 < count)
        change(phrase_time(first, to + 1, PHRASE_START), b);
    g_first = from, g_last = to, g_to_pick = 1;
    fprintf(stderr, LOG_PREFIX "%.3f-%.3f s: phrases %d-%d now (pick them in Riff Repeater)%s\n", a, b, from + 1, to + 1,
            a != g_a || b != g_b ? " (the range cut to the song's phrases)" : "");
}

// (On the game's thread, unlocked.) Riff Repeater's picked phrases set, as its menu sets them
static uintptr_t game_settings(void) {
    uintptr_t game = *(uintptr_t *)(g_slide + GAME), data = game ? *(uintptr_t *)(game + GAME_DATA) : 0;
    return data ? *(uintptr_t *)(data + DATA_SETTINGS) : 0;
}

// Riff Repeater's menu's Speed slider, while it's found (below)
#define SPEED_SLIDER "Speed"
#define ACCELERATOR_SLIDER "AcceleratorSpeedUp"  // (its Accelerator's switch: a slider from 0, off, to 1, on)
static uintptr_t g_speed_slider, g_accelerator_slider;
static int is_slider(uintptr_t at, const char *name);
static void set_slider(uintptr_t slider, float level);

// (On the game's thread, unlocked.) Riff Repeater's settings, as its menu sets them
static void set_riff(int player, float speed, int accelerator, int passes) {
    uintptr_t settings = game_settings();
    if (!settings)
        return;
    uint64_t xmm0 = 0;
    if (speed > 0.0f) {
        uint64_t args[2] = {settings, (uint64_t)player}, bits = 0;
        memcpy(&bits, &speed, sizeof speed);  // (a float: the low 32 bits of xmm0)
        g_call_guest(g_slide + SET_SPEED, args, 2, &bits, 1, &xmm0);
        uintptr_t slider = g_speed_slider;  // (its menu open: its slider moves with it)
        if (slider && is_slider(slider, SPEED_SLIDER))
            set_slider(slider, speed);
    }
    if (accelerator >= 0) {
        uint64_t args[3] = {settings, (uint64_t)player, (uint64_t)accelerator};
        g_call_guest(g_slide + SET_ACCELERATOR, args, 3, NULL, 0, &xmm0);
        uintptr_t slider = g_accelerator_slider;  // (its menu open: its switch moves with it)
        if (slider && is_slider(slider, ACCELERATOR_SLIDER))
            set_slider(slider, accelerator ? 1.0f : 0.0f);
    }
    if (passes > 0) {
        uint64_t args[3] = {settings, (uint64_t)player, (uint64_t)passes};
        g_call_guest(g_slide + SET_PASSES, args, 3, NULL, 0, &xmm0);
    }
    fprintf(stderr, LOG_PREFIX "Riff Repeater: speed %g%%, Accelerator %d, %d passes\n", speed, accelerator, passes);
}

static void pick_phrases(int player, int first, int last) {
    uintptr_t settings = game_settings();
    if (!settings)
        return;
    uint64_t xmm0 = 0, from[3] = {settings, (uint64_t)player, (uint64_t)first};
    uint64_t to[3] = {settings, (uint64_t)player, (uint64_t)last};
    g_call_guest(g_slide + PICK_FIRST, from, 3, NULL, 0, &xmm0);
    g_call_guest(g_slide + PICK_LAST, to, 3, NULL, 0, &xmm0);
    fprintf(stderr, LOG_PREFIX "Riff Repeater's picked phrases: %d-%d\n", first + 1, last + 1);
}

// (On the game's thread.) The game's UI, the screen it's on and that one's name, as the game finds them ("": none)
static uintptr_t ui(void) {
    return *(uintptr_t *)(g_slide + UI);
}

static void screen_name(char *out, size_t size) {
    uintptr_t screen = ui() ? *(uintptr_t *)(ui() + UI_SCREEN) : 0;
    const char *name = NULL;
    if (screen)
        name = *(uintptr_t *)(screen + SCREEN_NAME_END) == screen + SCREEN_NAME_INSIDE
                   ? (const char *)(screen + SCREEN_NAME)
                   : *(const char **)(screen + SCREEN_NAME);
    size_t n = 0;
    for (; name && n + 1 < size && name[n] > ' ' && name[n] < 0x7f; n++)  // (as a word)
        out[n] = name[n];
    out[n] = 0;
}

static int ends_with(const char *text, const char *end) {
    size_t n = strlen(text), m = strlen(end);
    return n >= m && !strcmp(text + n - m, end);
}

// (On the game's thread.) The song paused as the game pauses it when it loses focus: its pause event, to the menu
// taking UI events (if it takes them)
static void pause_song(void) {
    uintptr_t menu = ui() ? *(uintptr_t *)(ui() + UI_MENU) : 0;
    uint64_t xmm0 = 0, args[3] = {menu, PAUSE_EVENT, 0};
    if (!menu || !(g_call_guest(g_slide + UI_ACCEPTS, args, 1, NULL, 0, &xmm0) & 0xff))
        return;
    g_call_guest(g_slide + UI_EVENT, args, 3, NULL, 0, &xmm0);
    fprintf(stderr, LOG_PREFIX "paused\n");
}

// (On the game's thread.) Riff Repeater's settings opened over the song, as its own key opens them: its event, to the
// menu taking UI events (the song's screen; if it takes them)
static void open_riff_repeater(void) {
    uintptr_t menu = ui() ? *(uintptr_t *)(ui() + UI_MENU) : 0;
    uint64_t xmm0 = 0, args[3] = {menu, RIFF_EVENT, 0};
    if (!menu || !(g_call_guest(g_slide + UI_ACCEPTS, args, 1, NULL, 0, &xmm0) & 0xff)) {
        fprintf(stderr, LOG_PREFIX "Riff Repeater not opened: the screen takes no UI events now\n");
        return;
    }
    g_call_guest(g_slide + UI_EVENT, args, 3, NULL, 0, &xmm0);
    fprintf(stderr, LOG_PREFIX "Riff Repeater opened\n");
}

// --- RS-Keylights' menus in the game: an RS-KEYLIGHTS row in Learn a Song's pause menu, and its screen ------------
// The game's menus are JSON entries (Static.UI.Menus.Entries, its ui_menu_*.database.json), found by their Id as each
// menu opens (ui_menu_entry): ours are added to the game's own copy, in memory, once, as it shows its first screen, so
// it opens them as its own (none of its files changed). The pause menu gets a row whose OnSelect (ChangeMenu) its own
// press follows, switching to our screen; the screen is the game's generic button list (MenuButtonsList, which no menu
// of the game's uses), with the pause menu's look: its movie, templates, background, transitions and button hints.
// Its base Back opens the pause menu again (BackStage). Built field by field, with copies of the pause menu's own
// objects (a value set into another object leaves its own: the pause menu, without its templates, crashed the game).
#define GAME_ROOT_GET 0x100099a20    // () -> the game's root
#define GAME_DATABASE 0x10009d000    // (ref *out, root): its database (the Static JSON), a reference
#define JSON_FIND 0x100106350        // (object, "a.b.c") -> the member there, or 0 (no reference taken)
#define JSON_KEY_MAKE 0x1000f5950    // (key *out, text)
#define JSON_KEY_FREE 0x1000f59b0    // (key *)
#define JSON_SET_TEXT 0x1000fd3f0    // (ref *out, object, key *, text)
#define JSON_SET_BOOL 0x1000fd300    // (ref *out, object, key *, bool)
#define JSON_SET_NUMBER 0x1000fd380  // (ref *out, object, key *, double: xmm0)
#define JSON_GET_NUMBER 0x100106190  // (double *out, object, name) -> bool: there
#define JSON_GET_BOOL 0x100106130    // (uint8_t *out, object, name) -> bool: there
#define JSON_OBJECT_SET 0x1000fba70  // (object, key *, ref *value): the member set to it (with a reference of its own)
#define EFD_ALLOC 0x1012efc90        // (size, 0): the game's memory
#define PROPERTY_OBJECT_CTOR 0x1000f9ad0  // (0x78 bytes): an empty JSON object
#define PAUSE_STAGE "LearnASong_Pause"
#define MENU_STAGE "RSKeylights"  // our screen's Id (its name in the state: "screen=RSKeylights"), and its alias
#define MENU_ALIAS "rskeylights"
#define MENU_ROW "rsKeylights"    // its row in the pause menu
#define MIXER_STAGE "RSKeylights_Mixer"  // its TONE MIXER: rs-keylights' volumes (below)
#define MIXER2_STAGE "RSKeylights_Mixer2"  // the new mixer, on our own movie (OUR_MOVIES): the Launchkey's mixer page
#define MIXER2_ALIAS "rskeys_mixer2"
#define MIXER_MOVIE "LAS_SongOptionsPhraseSelect"  // our mixer movie, as a menu names it (OUR_MOVIES: a game movie's name)
#define MIXER_ALIAS "rskeys_mixer"
#define TONES_STAGE "RSKeylights_Tones"  // its TONES: each part's tone, Left/Right stepping it (below)
#define TONES_ALIAS "rskeys_tones"
static int g_menus;  // 1 added (or found added: riffloop loaded again), -1 couldn't be (said once)

typedef struct {
    uint64_t w[2];
} jkey;

static uint64_t call4(uint64_t fn, int n, uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    uint64_t xmm0 = 0, args[4] = {a, b, c, d};
    return g_call_guest(g_slide + fn, args, n, NULL, 0, &xmm0);
}

// A JSON value's AddRef (slot 0) or Release (slot 1)
static void ref_slot(uint64_t value, int slot) {
    if (!value)
        return;
    uint64_t xmm0 = 0, fn = *(uint64_t *)(*(uint64_t *)value + 8 * (uint64_t)slot), args[1] = {value};
    g_call_guest(fn, args, 1, NULL, 0, &xmm0);
}

static jkey key_of(const char *text) {
    jkey k = {{0, 0}};
    call4(JSON_KEY_MAKE, 2, (uintptr_t)&k, (uintptr_t)text, 0, 0);
    return k;
}

static uint64_t jfind(uint64_t object, const char *path) {
    return object ? call4(JSON_FIND, 2, object, (uintptr_t)path, 0, 0) : 0;
}

static void jtext(uint64_t object, const char *name, const char *text) {
    jkey k = key_of(name);
    uint64_t out = 0;
    call4(JSON_SET_TEXT, 4, (uintptr_t)&out, object, (uintptr_t)&k, (uintptr_t)text);
    ref_slot(out, 1);
    call4(JSON_KEY_FREE, 1, (uintptr_t)&k, 0, 0, 0);
}

static void jbool(uint64_t object, const char *name, int value) {
    jkey k = key_of(name);
    uint64_t out = 0;
    call4(JSON_SET_BOOL, 4, (uintptr_t)&out, object, (uintptr_t)&k, (uint64_t)(value != 0));
    ref_slot(out, 1);
    call4(JSON_KEY_FREE, 1, (uintptr_t)&k, 0, 0, 0);
}

static void jnumber(uint64_t object, const char *name, double value) {
    jkey k = key_of(name);
    uint64_t out = 0, bits = 0, xmm0 = 0, args[3] = {(uintptr_t)&out, object, (uintptr_t)&k};
    memcpy(&bits, &value, sizeof bits);
    g_call_guest(g_slide + JSON_SET_NUMBER, args, 3, &bits, 1, &xmm0);
    ref_slot(out, 1);
    call4(JSON_KEY_FREE, 1, (uintptr_t)&k, 0, 0, 0);
}

// The member NAME of an object set to VALUE (VALUE itself: one of ours, new; see jput_copy)
static void jput(uint64_t object, const char *name, uint64_t value) {
    if (!object || !value)
        return;
    jkey k = key_of(name);
    uint64_t ref = value;
    ref_slot(value, 0);
    call4(JSON_OBJECT_SET, 3, object, (uintptr_t)&k, (uintptr_t)&ref, 0);
    ref_slot(value, 1);
    call4(JSON_KEY_FREE, 1, (uintptr_t)&k, 0, 0, 0);
}

// The member NAME set to a copy of VALUE (its slot 4: Clone, a reference of its own; as the game copies its menus'
// templates). Never VALUE itself: set as a member of another object, a value leaves the one it was in.
static void jput_copy(uint64_t object, const char *name, uint64_t value) {
    if (!object || !value)
        return;
    uint64_t copy = 0, xmm0 = 0, fn = *(uint64_t *)(*(uint64_t *)value + 0x20), args[2] = {(uintptr_t)&copy, value};
    g_call_guest(fn, args, 2, NULL, 0, &xmm0);
    if (copy) {
        jput(object, name, copy);
        ref_slot(copy, 1);
    }
}

// A new, empty object as the member NAME (its parent holds it; 0 if it couldn't be made)
static uint64_t jobject(uint64_t object, const char *name) {
    uint64_t made = object ? call4(EFD_ALLOC, 2, 0x78, 0, 0, 0) : 0;
    if (!made)
        return 0;
    call4(PROPERTY_OBJECT_CTOR, 1, made, 0, 0, 0);
    jput(object, name, made);
    return made;
}

static double jget_number(uint64_t object, const char *name, double otherwise) {
    double got = 0.0;
    return object && (call4(JSON_GET_NUMBER, 3, (uintptr_t)&got, object, (uintptr_t)name, 0) & 0xff) ? got : otherwise;
}

static int jget_bool(uint64_t object, const char *name) {
    uint8_t got = 0;
    return object && (call4(JSON_GET_BOOL, 3, (uintptr_t)&got, object, (uintptr_t)name, 0) & 0xff) && got;
}

// A row of a list: a button, its label, where it's sorted, and the screen it opens (NULL: none of its own)
static uint64_t jbutton(uint64_t buttons, const char *id, const char *label, double order, const char *stage) {
    uint64_t row = jobject(buttons, id);
    if (!row)
        return 0;
    jtext(row, "ID", id);
    jtext(row, "Component", "RSButton");
    jtext(row, "Label", label);
    jtext(row, "State", "up");
    jnumber(row, "SortOrder", order);
    if (stage) {
        uint64_t on = jobject(row, "OnSelect");
        jtext(on, "id", "ChangeMenu");
        jtext(on, "StageId", stage);
    }
    return row;
}

// (On the game's thread.) The pause menu's row and our screen, added to the game's menus: 1 if they're there
static int make_menus(void) {
    uint64_t root = call4(GAME_ROOT_GET, 0, 0, 0, 0, 0), db = 0;
    if (!root)
        return 0;
    call4(GAME_DATABASE, 2, (uintptr_t)&db, root, 0, 0);
    uint64_t entries = jfind(db, "UI.Menus.Entries"), pause = jfind(entries, PAUSE_STAGE);
    uint64_t pause_view = jfind(pause, "View"), buttons = jfind(pause_view, "Definition.Buttons");
    int made = 0;
    if (!buttons) {
        fprintf(stderr, LOG_PREFIX "RS-Keylights' menus not added: the game's menus have no %s with buttons\n",
                PAUSE_STAGE);
    } else if (jfind(buttons, MENU_ROW) && jfind(entries, MENU_STAGE)) {
        made = 1;  // (riffloop loaded again: they're there; a row added since, added)
        uint64_t rows = jfind(entries, MENU_STAGE ".View.Definition.Buttons");
        if (rows && !jfind(rows, "ktones"))
            jbutton(rows, "ktones", "TONES", 2, TONES_STAGE);
        if (rows && !jfind(rows, "kmixer2"))
            jbutton(rows, "kmixer2", "MIXER (NEW)", 4, MIXER2_STAGE);
    } else {
        // After its MIXER: the rows after it one place on, for ours (each row's SortOrder a whole number of its own,
        // the list's place for it: two of the same break the list, and the game with it)
        static const char *const ROWS[] = {"ResumeSong", "RestartSong", "tuner", "mixer", "chordbook", "ExitSong"};
        double after = jget_number(jfind(buttons, "mixer"), "SortOrder", 4.0) + 1.0;
        for (size_t i = 0; i < sizeof ROWS / sizeof ROWS[0]; i++) {
            uint64_t row = jfind(buttons, ROWS[i]);
            double order = jget_number(row, "SortOrder", -1.0);
            if (order >= after)
                jnumber(row, "SortOrder", order + 1.0);
        }
        jbutton(buttons, MENU_ROW, "RS-KEYLIGHTS", after, MENU_STAGE);
        uint64_t menu = jobject(entries, MENU_STAGE), controller = jobject(menu, "Controller");
        jtext(controller, "ClassName", "MenuButtonsList");
        jtext(controller, "Id", MENU_STAGE);
        jtext(controller, "Alias", MENU_ALIAS);
        jtext(controller, "BackStage", PAUSE_STAGE);
        jput_copy(controller, "Childs", jfind(pause, "Controller.Childs"));
        uint64_t view = jobject(menu, "View");
        jtext(view, "MovieName", "PauseMenu");
        jput_copy(view, "ItemTemplate", jfind(pause_view, "ItemTemplate"));
        jput_copy(view, "ChangeTemplate", jfind(pause_view, "ChangeTemplate"));
        jput_copy(view, "StatesTemplate", jfind(pause_view, "StatesTemplate"));
        uint64_t definition = jobject(view, "Definition");
        jtext(definition, "Title", "RS-KEYLIGHTS");
        jtext(definition, "MenuType", "InGame");
        jput_copy(definition, "Images", jfind(pause_view, "Definition.Images"));
        uint64_t rows = jobject(definition, "Buttons");
        uint64_t mixer = jbutton(rows, "kmixer", "TONE MIXER", 0, MIXER_STAGE);
        jbool(jobject(mixer, "States"), "Default", 1);  // (the row focused first)
        jbutton(rows, "ktones", "TONES", 1, TONES_STAGE);
        jbutton(rows, "kmixer2", "MIXER (NEW)", 4, MIXER2_STAGE);
        jput_copy(menu, "Transitions", jfind(pause, "Transitions"));
        made = jfind(buttons, MENU_ROW) && jfind(entries, MENU_STAGE) && jfind(entries, MENU_STAGE ".View.Definition.Buttons.kmixer");
        fprintf(stderr, LOG_PREFIX "RS-Keylights' menus %s Learn a Song's pause menu\n", made ? "added to" : "not added to");
    }
    ref_slot(db, 1);
    return made;
}

// (On the game's thread.) Whether Wwise can be called
static int wwise(void) {
    return g_call_guest && *(unsigned char *)(g_slide + AK_READY);
}

// (On the game's thread.) The game's Music volume as its mixer has it; -1 if it can't be asked (no profile yet)
static float music(void) {
    static float value;  // (not on this stack: the game's code writes it)
    if (!wwise() || !game_settings())
        return -1.0f;
    value = -1.0f;
    uint64_t xmm0 = 0, args[3] = {MIXER_PLAYER, (uintptr_t)MUSIC, (uintptr_t)&value};
    return g_call_guest(g_slide + OPTION_FLOAT, args, 3, NULL, 0, &xmm0) & 0xff ? value : -1.0f;
}

// (On the game's thread.) The game's Music volume set, as its mixer menu sets it
static void set_music(float level) {
    if (music() < 0.0f)
        return;
    uint64_t xmm0 = 0, bits = 0, args[2] = {MIXER_PLAYER, (uintptr_t)MUSIC};
    memcpy(&bits, &level, sizeof level);  // (a float: the low 32 bits of xmm0)
    g_call_guest(g_slide + SET_OPTION_FLOAT, args, 2, &bits, 1, &xmm0);
}

// (On the game's thread.) A key pressed (or let go), as typed
static void type(int key, int code) {
    uint64_t xmm0 = 0, args[3] = {(uint64_t)code, (uint64_t)KEYS[key].code, (uint64_t)KEYS[key].character};
    g_call_guest(g_slide + INPUT_SINK, args, 3, NULL, 0, &xmm0);
}

// (Locked.) A key waiting to be typed; 0, or -1 if too many are
static int key_waiting(int key) {
    if (g_keys_waiting == KEYS_WAITING)
        return -1;
    g_keys[g_keys_waiting++] = key;
    return 0;
}

// Learn a Song's song list (its screen, SONG_LIST_SCREEN): an object of its own (SONG_LIST_CLASS), found in the
// game's memory by its class while the screen shows, with its rows (each starting with its key: the song's, e.g.
// "3DooAway") and the key of the highlighted one; the game's own method moves the highlight (and its screen, and
// plays its tick)
#define SONG_LIST_SCREEN "LearnASong_Songs"
#define SONG_LIST_CLASS 0x1017fcb40
#define LIST_FOCUS 0x2e8  // a string: the highlighted row's key
#define LIST_ROWS 0x320   // a vector of ROW_SIZE-byte rows, each starting with its key (a string)
#define ROW_SIZE 0x20
#define MOST_ROWS 100000
#define LIST_MOVE_UP 0x1002ee890  // (list, n): the highlight n rows up from the one it's on (n < 0: down)
#define KEY_MOST 128
static uintptr_t g_list;  // the list, while it's one (its class checked as it's used)
static char g_focus_to[KEY_MOST];  // a key to highlight (on the game's thread)
static int g_to_focus;

// A string of the game's (16 bytes inside it while short, else a pointer to it; then its end, and its capacity's
// end), copied (safely, KEY_MOST - 1 characters at most); 0, or -1 if it isn't one
static int game_string(uintptr_t at, char *out) {
    uintptr_t head[4];
    if (!peek(at, head, sizeof head))
        return -1;
    uintptr_t begin = head[3] == at + 0x10 ? at : head[0], end = head[2];
    if (end < begin || end - begin >= KEY_MOST || (end > begin && !peek(begin, out, end - begin)))
        return -1;
    out[end - begin] = 0;
    return 0;
}

static int song_list_rows(uintptr_t list, uintptr_t *first) {
    uintptr_t rows[2];
    if (!peek(list + LIST_ROWS, rows, sizeof rows) || rows[1] < rows[0] || (rows[1] - rows[0]) % ROW_SIZE ||
        (rows[1] - rows[0]) / ROW_SIZE > MOST_ROWS)
        return -1;
    *first = rows[0];
    return (int)((rows[1] - rows[0]) / ROW_SIZE);
}

struct list_search {
    uint64_t want;
    uintptr_t at;
};

// Whether what's at an address is a song list: its class, rows, and a highlighted one (copies of its class, in
// variables and stacks, have neither)
static int is_song_list(uintptr_t at) {
    uint64_t class = 0;
    uintptr_t first;
    char key[KEY_MOST];
    return peek(at, &class, sizeof class) && class == g_slide + SONG_LIST_CLASS && song_list_rows(at, &first) > 0 &&
           game_string(at + LIST_FOCUS, key) == 0 && key[0];
}

static int list_in_page(uintptr_t at, const uint64_t *page, size_t size, void *user) {
    struct list_search *search = user;
    for (size_t i = 0; i < size / 8; i++)
        if (page[i] == search->want && is_song_list(at + i * 8)) {
            search->at = at + i * 8;
            return 1;
        }
    return 0;
}

// The song list, found (again) if it isn't the one known; 0 if there's none
static uintptr_t song_list(void) {
    if (g_list && is_song_list(g_list))
        return g_list;
    struct list_search search = {g_slide + SONG_LIST_CLASS, 0};
    each_page(list_in_page, &search);
    return g_list = search.at;
}

// The game's mixer menu (its screen, MIXER_SCREEN), while it's open: an object of its own (MIXER_CLASS), found in the
// game's memory by its class, as the song list is. Its sliders are objects too (SLIDER_CLASS), kept by the menu in a
// map by their keys (MIXER_KEYS, in the order of their names, MIXER_SLIDERS). A slider given a value as its own
// handling of the arrow keys gives it one (SLIDER_SET, then SLIDER_SHOW) moves, its number with it: done to the Music
// slider after the Music volume is set here, the open menu shows it.
#define MIXER_SCREEN "MixerMenu"
#define MIXER_CLASS 0x10180c938
#define MIXER_SLIDERS 0x308   // a vector of its sliders' names (NAME_SIZE-byte strings: musicVolume, guitarVolume...)
#define MIXER_KEYS 0x320      // and of their keys in its map of them (Buttons.musicVolume.States...)
#define NAME_SIZE 0x20
#define MIXER_MAP 0x88        // the map: its sliders by their keys
#define MAP_FIND 0x1002e6380  // (map, key) -> where it is in it; the map itself: not in it
#define MAP_AT 0x1002e5df0    // (map, key) -> where its slider's pointer is (added, if it weren't there)
#define MUSIC_SLIDER "musicVolume"
#define SLIDER_CLASS 0x101803f70
#define SLIDER_SET 0x100521ab0   // (slider, bool even if it's the same, float value): its value, and its number
#define SLIDER_SHOW 0x100521ca0  // (slider): its handle where its value is
static uintptr_t g_mixer;  // the menu, while it's one (its class checked as it's used)

static int is_mixer(uintptr_t at) {
    uint64_t class = 0;
    uintptr_t names[2], keys[2];
    return peek(at, &class, sizeof class) && class == g_slide + MIXER_CLASS &&
           peek(at + MIXER_SLIDERS, names, sizeof names) && names[0] && names[1] > names[0] &&
           (names[1] - names[0]) % NAME_SIZE == 0 && names[1] - names[0] <= 64 * NAME_SIZE &&
           peek(at + MIXER_KEYS, keys, sizeof keys) && keys[0] && keys[1] - keys[0] == names[1] - names[0];
}

static int mixer_in_page(uintptr_t at, const uint64_t *page, size_t size, void *user) {
    struct list_search *search = user;
    for (size_t i = 0; i < size / 8; i++)
        if (page[i] == search->want && is_mixer(at + i * 8)) {
            search->at = at + i * 8;
            return 1;
        }
    return 0;
}

// The mixer menu, found (again) if it isn't the one known; 0 if there's none
static uintptr_t mixer_menu(void) {
    if (g_mixer && is_mixer(g_mixer))
        return g_mixer;
    struct list_search search = {g_slide + MIXER_CLASS, 0};
    each_page(mixer_in_page, &search);
    return g_mixer = search.at;
}

// A menu's slider, given a value as its own handling of the arrow keys gives it one: its number that value, and its
// handle there, or at its end for one past its range (Riff Repeater's speed slider stops at 100%, the speed and its
// number going on past it)
#define SLIDER_NAME 0x28  // its name (a string: Speed, Mastery...)
#define SLIDER_VALUE 0xb8  // its value (a float)
#define SLIDER_MIN 0xc8   // its range (floats)
#define SLIDER_MAX 0xcc
static void set_slider(uintptr_t slider, float level) {
    float range[2];
    if (!peek(slider + SLIDER_MIN, range, sizeof range) || !(range[1] > range[0]))
        return;
    float within = level < range[0] ? range[0] : level > range[1] ? range[1] : level;
    uint64_t xmm0 = 0, bits = 0, args[2] = {slider, 1};
    memcpy(&bits, &level, sizeof level);
    g_call_guest(g_slide + SLIDER_SET, args, 2, &bits, 1, &xmm0);
    *(float *)(slider + SLIDER_VALUE) = within;  // (its handle: where its own range has it)
    g_call_guest(g_slide + SLIDER_SHOW, args, 1, NULL, 0, &xmm0);
    *(float *)(slider + SLIDER_VALUE) = level;
}

// Riff Repeater's menu's speed slider (on its screens, RIFF_SCREENS), found in the game's memory by its class and
// name, and kept while it's still one (SPEED_SLIDER, g_speed_slider: above)
#define RIFF_SCREENS "RiffRepeater"  // (in their names: LearnASong_RiffRepeater, RiffRepeater_Pause...)

static int is_slider(uintptr_t at, const char *name) {
    uint64_t class = 0;
    char said[KEY_MOST];
    return peek(at, &class, sizeof class) && class == g_slide + SLIDER_CLASS &&
           game_string(at + SLIDER_NAME, said) == 0 && !strcmp(said, name);
}

struct slider_search {
    uint64_t want;
    const char *name;
    uintptr_t at;
};

static int slider_in_page(uintptr_t at, const uint64_t *page, size_t size, void *user) {
    struct slider_search *search = user;
    for (size_t i = 0; i < size / 8; i++)
        if (page[i] == search->want && is_slider(at + i * 8, search->name)) {
            search->at = at + i * 8;
            return 1;
        }
    return 0;
}

// A slider of a name, found (again) if the one known (*known) isn't it; 0 if there's none
static uintptr_t slider_named(const char *name, uintptr_t *known) {
    if (*known && is_slider(*known, name))
        return *known;
    struct slider_search search = {g_slide + SLIDER_CLASS, name, 0};
    each_page(slider_in_page, &search);
    return *known = search.at;
}

// (On the game's thread, on its screen.) The mixer menu, open, with its Music slider at a level
static void show_in_mixer(float level) {
    uintptr_t menu = g_mixer, names[2], keys[2];
    if (!menu || !is_mixer(menu) || !peek(menu + MIXER_SLIDERS, names, sizeof names) ||
        !peek(menu + MIXER_KEYS, keys, sizeof keys))
        return;
    for (uintptr_t i = 0; i < (names[1] - names[0]) / NAME_SIZE; i++) {
        char name[KEY_MOST];
        if (game_string(names[0] + i * NAME_SIZE, name) != 0 || strcmp(name, MUSIC_SLIDER))
            continue;
        uint64_t xmm0 = 0, class = 0, args[2] = {menu + MIXER_MAP, keys[0] + i * NAME_SIZE};
        if (g_call_guest(g_slide + MAP_FIND, args, 2, NULL, 0, &xmm0) == menu + MIXER_MAP)
            return;  // (no slider of that key)
        uintptr_t at = (uintptr_t)g_call_guest(g_slide + MAP_AT, args, 2, NULL, 0, &xmm0), slider = 0;
        if (at && peek(at, &slider, sizeof slider) && slider && peek(slider, &class, sizeof class) &&
            class == g_slide + SLIDER_CLASS)
            set_slider(slider, level);
        return;
    }
}

// The row a key's on (-1: none), and how many there are: near the last one found first (a step or a flick away, as
// it's mostly asked), then all of them
#define NEAR_ROWS 64
static _Atomic int g_last_row;

static int row_of(uintptr_t list, const char *key, int *count) {
    uintptr_t first;
    char row[KEY_MOST];
    *count = song_list_rows(list, &first);
    int near = g_last_row;
    for (int d = 0; d <= NEAR_ROWS; d++)
        for (int i = near - d; i <= near + d; i += d ? 2 * d : 1)
            if (i >= 0 && i < *count && game_string(first + (uintptr_t)i * ROW_SIZE, row) == 0 && !strcmp(row, key))
                return g_last_row = i;
    for (int i = 0; i < *count; i++)
        if (game_string(first + (uintptr_t)i * ROW_SIZE, row) == 0 && !strcmp(row, key))
            return g_last_row = i;
    return -1;
}

static int song_list_rows(uintptr_t list, uintptr_t *first);

// (On the game's thread.) The highlight moved n rows up (n < 0: down), to the list's first or last at most
#define WHEEL_ROWS 1  // rows a step of the mouse's wheel (or a trackpad's) moves it
static void move_rows(uintptr_t list, int n) {
    char now[KEY_MOST];
    int count, from;
    if (!list || game_string(list + LIST_FOCUS, now) || (from = row_of(list, now, &count)) < 0)
        return;
    n = from - n < 0 ? from : from - n >= count ? from - (count - 1) : n;
    if (!n)
        return;
    uint64_t xmm0 = 0, args[2] = {list, (uint64_t)(int64_t)n};
    g_call_guest(g_slide + LIST_MOVE_UP, args, 2, NULL, 0, &xmm0);
}

// Input, on the game's thread: on the song list, the mouse's wheel (a step: input code 6, a = 1 up) moves its
// highlight, as the game's own wheel doesn't
#define INPUT_WHEEL 6
static int g_movie_keys[16];  // (the game's thread) the new mixer's keys (Flash's codes), not given its movie yet
static int g_movie_keys_n;
static char g_mouse[8];  // (the game's thread) the new mixer's mouse button, down (1) or up, not told its movie yet
static int g_mouse_n;
static int g_pointer_x = -1, g_pointer_y = -1;  // (the game's thread) the pointer on it, in the game's pixels
static int g_pointer_told_x = -1, g_pointer_told_y = -1;  // (and as its movie was told it last)

static void menu_arrow(int step);

static int wheel_pre(void *c, void *user) {
    (void)user;
    guest_regs *g = c;
    int code = (int)g->r[RDI], key = (int)g->r[RSI];
    if ((code == KEY_DOWN || code == KEY_UP) && g_call_guest) {  // the new mixer's keys: its movie's, not its menu's
        static const int MAC[] = {MAC_KEY_LEFT, MAC_KEY_RIGHT, 126, 125, MAC_KEY_RETURN, MAC_KEY_ENTER, 49};
        static const int FLASH[] = {37, 39, 38, 40, 13, 13, 32};  // (Flash's key codes: Left, Right, Up, Down, Enter,
        for (size_t i = 0; i < sizeof MAC / sizeof MAC[0]; i++) {  // Space)
            if (key != MAC[i])
                continue;
            pthread_mutex_lock(&g_lock);
            int ours = !strcmp(g_screen, MIXER2_STAGE);
            pthread_mutex_unlock(&g_lock);
            if (!ours)
                break;
            if (code == KEY_DOWN && g_movie_keys_n < (int)(sizeof g_movie_keys / sizeof g_movie_keys[0]))
                g_movie_keys[g_movie_keys_n++] = FLASH[i];
            g->r[RSP] += 8;  // (the call done here: the game's menu doesn't get it)
            return 1;
        }
    }
    if ((int)g->r[RDI] == KEY_DOWN && ((int)g->r[RSI] == MAC_KEY_RETURN || (int)g->r[RSI] == MAC_KEY_ENTER)) {
        g_return_down = 1;  // (the press that follows: Return's, not a click's)
        g_return_frame = g_frames;
        return 0;
    }
    if ((int)g->r[RDI] == KEY_DOWN && ((int)g->r[RSI] == MAC_KEY_LEFT || (int)g->r[RSI] == MAC_KEY_RIGHT) &&
        g_call_guest) {
        menu_arrow((int)g->r[RSI] == MAC_KEY_LEFT ? -1 : 1);  // (our screens' Left/Right: their movies keep the arrows)
        return 0;
    }
    if ((int)g->r[RDI] != INPUT_WHEEL || !g_call_guest)
        return 0;  // (never nonzero: that's for a hook that did the call itself)
    pthread_mutex_lock(&g_lock);
    int on_list = !strcmp(g_screen, SONG_LIST_SCREEN);
    pthread_mutex_unlock(&g_lock);
    if (on_list && g_list && is_song_list(g_list))
        move_rows(g_list, (int)g->r[RSI] ? WHEEL_ROWS : -WHEEL_ROWS);
    return 0;
}

// (On the game's thread.) A song highlighted, as the list's own moves do
static void focus_song(const char *key) {
    uintptr_t list = g_list;
    char now[KEY_MOST];
    int count, from, to;
    if (!list || game_string(list + LIST_FOCUS, now) || (from = row_of(list, now, &count)) < 0 ||
        (to = row_of(list, key, &count)) < 0 || from == to)
        return;
    uint64_t xmm0 = 0, args[2] = {list, (uint64_t)(int64_t)(from - to)};
    g_call_guest(g_slide + LIST_MOVE_UP, args, 2, NULL, 0, &xmm0);
}

// (Listener's thread.) "songs row=I of=N key=K" (the highlighted song), or "songs -" without the list; "songs list
// FROM N" its keys from row FROM; "focus K" a song highlighted (on the game's thread)
static void songs_command(const char *text, char *out, size_t size) {
    char screen[sizeof g_screen], key[KEY_MOST];
    pthread_mutex_lock(&g_lock);
    memcpy(screen, g_screen, sizeof screen);
    pthread_mutex_unlock(&g_lock);
    uintptr_t list = strcmp(screen, SONG_LIST_SCREEN) ? 0 : song_list(), first;
    int from, n, count;
    if (!list) {
        snprintf(out, size, "songs -");
    } else if (sscanf(text, "songs list %d %d", &from, &n) == 2) {
        count = song_list_rows(list, &first);
        size_t k = (size_t)snprintf(out, size, "songs of=%d", count);
        for (int i = from < 0 ? 0 : from; i < count && i < from + n && k + KEY_MOST + 2 < size; i++)
            if (game_string(first + (uintptr_t)i * ROW_SIZE, key) == 0)
                k += (size_t)snprintf(out + k, size - k, " %s", key);
    } else if (!strncmp(text, "focus ", 6) && strlen(text + 6) < KEY_MOST && !strchr(text + 6, ' ')) {
        pthread_mutex_lock(&g_lock);
        strcpy(g_focus_to, text + 6), g_to_focus = 1;
        pthread_mutex_unlock(&g_lock);
        snprintf(out, size, "songs focusing %s", text + 6);
    } else if (game_string(list + LIST_FOCUS, key) == 0) {
        int row = row_of(list, key, &count);
        snprintf(out, size, "songs row=%d of=%d key=%s", row, count, key);
    } else {
        snprintf(out, size, "songs -");
    }
}

// --- The TONE MIXER: rs-keylights' volumes as sliders, kept in step with it -------------------------------------
// rs-keylights sends its rows ("kmix ID,PERCENT,LABEL;..."), whenever they change: off the screen, its entry is made
// (again) from them, a slider each (RSSlider, 0-100, its value InitialValue), on the game mixer's look (its movie,
// templates, transitions); on it, a value sent moves its slider as the arrow keys do, and a slider moved here waits
// for rs-keylights to ask ("kmixed": "kmixed ID=PERCENT ..."), to set its own. The screen's the game's generic list,
// whose base input moves a focused slider; it's found by its alias, its sliders by their IDs (its list's map).
#define LIST_CLASS 0x10187c0e0          // MenuButtonsList's vtable (our screens': no game menu uses it)
#define UI_SERVICE 0x28                 // the UI's service: ui_manager+0x28 (ui_service_of)
#define UI_FIND_CONTROLLER 0x100303d90  // (service, gstr *alias) -> the live menu of that alias, or 0
#define LIST_NAMES 0x308                // a list's rows' IDs (NAME_SIZE-byte strings), and their keys
#define LIST_KEYS 0x320                 // (Buttons.ID.States), and its map of controls by key
#define LIST_MAP 0x88
#define JSON_SET_ARRAY 0x1000fd270      // (ref *out, object, key *): a new array as the member
#define JSON_ARRAY_ADD 0x1000ed5e0      // (array, ref value)
#define NUM_INTERN 0x1000f8f10          // (ref *out, double: xmm0): a number value
#define KMIX_MOST 12
typedef struct {
    char id[16], label[40];
    float value;  // percent
    int muted;
    int lights;     // its lit keys (0 to 4; the drum part's beat lights, the keys' own: 0 or 1); -1: none to light
    char kind[12];  // lead, rhythm, bass, drums, keys, music (the game's), all (rs-keylights' sound): its colour
} kmix_row;
static kmix_row g_kmix[KMIX_MOST];  // (locked) as rs-keylights sent them last
static int g_kmix_n;
static unsigned g_kmix_gen;  // (locked) one more each time they change
static char g_kmixed[480];   // (locked) the sliders moved in the game, not asked for yet: " ID=PERCENT" each
static unsigned g_kmix_built, g_kmix_shown_gen;  // (the game's thread) the rows the entry and the screen have
static float g_kmix_shown[KMIX_MOST];  // (the game's thread) each slider's value as last set, or seen
static int g_mixer_frames;  // (the game's thread) frames the TONE MIXER has been open (0: it isn't)
#define MIXER_HOLD 30  // frames after a slider's moved here when rs-keylights' rows don't move it (theirs come back late)
static int g_kmix_moved_at[KMIX_MOST], g_kmix_held[KMIX_MOST];  // (the game's thread) the frame each was moved here;
// whether rows came for it meanwhile
static int g_kmix_shown_muted[KMIX_MOST];  // (the game's thread) each row's mute, as its label says it
static int g_kmix_relabel;  // (the game's thread) the open screen's labels to show again (its data sent again)
#define LIST_PRESS_SLOT 55  // a list's press (MenuButtonsList's: ours in its place, for the TONE MIXER's rows)
#define LIST_ID 0xb8        // a menu's Id and alias (game strings)
#define LIST_ALIAS 0xd8
#define LIST_PRESSED 0x2e8  // the pressed row's path: Buttons.ID.States
#define LIST_BUTTONS 0x290  // its rows' JSON objects, by ID (as the movie gets them)
#define LIST_STATE 0x18c    // 0x12 idle; set to 0xf: its data sent to its movie again (its OnChange)
#define UI_PLAY_SOUND 0x1002d7c40  // (name): a sound of the game's menus (Nav_Select...)
static uint64_t g_list_press;  // the game's press of MenuButtonsList, while ours is in its place (0: it isn't)

// A row's label as it shows: its name, and MUTED
static void label_of(const kmix_row *row, char *out, size_t size) {
    snprintf(out, size, row->muted ? "%s (MUTED)" : "%s", row->label);
}

// "kmix ID,PERCENT,MUTED,LABEL,LIGHTS,KIND;..." (from rs-keylights; an older one's rows end after LABEL, or have no
// MUTED): its rows, kept; 0, or -1 if it isn't one
static int kmix_command(const char *text) {
    kmix_row rows[KMIX_MOST];
    memset(rows, 0, sizeof rows);
    int n = 0;
    for (const char *at = text + 5; *at && n < KMIX_MOST;) {
        const char *end = strchr(at, ';');
        size_t length = end ? (size_t)(end - at) : strlen(at);
        char row[96];
        if (length >= sizeof row)
            return -1;
        memcpy(row, at, length);
        row[length] = 0;
        char *value = strchr(row, ','), *muted = value ? strchr(value + 1, ',') : NULL;
        char *label = muted ? strchr(muted + 1, ',') : NULL;
        char *lights = label ? strchr(label + 1, ',') : NULL, *kind = lights ? strchr(lights + 1, ',') : NULL;
        if (muted && !label)  // (an rs-keylights from before the mutes: ID,PERCENT,LABEL)
            label = muted, muted = NULL;
        rows[n].lights = -1;
        if (lights && kind) {
            *lights++ = 0, *kind++ = 0;
            rows[n].lights = atoi(lights);
            snprintf(rows[n].kind, sizeof rows[n].kind, "%s", kind);
        }
        if (!value || !label || value == row || value - row >= (long)sizeof rows[n].id)
            return -1;
        *value++ = 0, *label++ = 0;
        if (muted)
            *muted++ = 0;
        snprintf(rows[n].id, sizeof rows[n].id, "%s", row);
        snprintf(rows[n].label, sizeof rows[n].label, "%s", label);
        rows[n].muted = muted && atoi(muted) != 0;
        rows[n].value = strtof(value, NULL);
        rows[n].value = rows[n].value < 0.0f ? 0.0f : rows[n].value > 100.0f ? 100.0f : rows[n].value;
        n++;
        at = end ? end + 1 : at + length;
    }
    pthread_mutex_lock(&g_lock);
    if (n != g_kmix_n || memcmp(rows, g_kmix, sizeof rows[0] * (size_t)n)) {
        memcpy(g_kmix, rows, sizeof rows[0] * (size_t)n);
        g_kmix_n = n;
        g_kmix_gen++;
    }
    pthread_mutex_unlock(&g_lock);
    return 0;
}

// "kmixed": the sliders moved in the game since it was last asked
static void kmixed_command(char *out, size_t size) {
    pthread_mutex_lock(&g_lock);
    snprintf(out, size, "kmixed%s", g_kmixed);
    g_kmixed[0] = 0;
    pthread_mutex_unlock(&g_lock);
}

// A number's JSON value added to an array
static void jarray_number(uint64_t array, double value) {
    uint64_t number = 0, bits = 0, xmm0 = 0, args[1] = {(uintptr_t)&number};
    memcpy(&bits, &value, sizeof bits);
    g_call_guest(g_slide + NUM_INTERN, args, 1, &bits, 1, &xmm0);
    if (number)
        call4(JSON_ARRAY_ADD, 2, array, number, 0, 0);
    ref_slot(number, 1);
}

// (The game's thread.) The TONE MIXER's entry made (again) from the rows: the screen opens on them
// A row's column in the new mixer, as on the Launchkey's mixer page: the song's parts 1 to 5 (in their order; parts
// counts them), the game's Music 6, the keys 7, all 8; -1: none (a sixth part)
static int mixer_column(const kmix_row *row, int *parts) {
    if (!strcmp(row->kind, "music"))
        return 5;
    if (!strcmp(row->kind, "keys"))
        return 6;
    if (!strcmp(row->kind, "all"))
        return 7;
    return *parts < 5 ? (*parts)++ : -1;
}

// A row's data for our mixer movie (MixerScene.as reads them): its value, mute, lit keys and kind
static void mixer_row(uint64_t row, const kmix_row *k) {
    jtext(row, "Label", k->label);
    jnumber(row, "Value", k->value);
    jbool(row, "Muted", k->muted);
    jnumber(row, "Lights", k->lights);
    jtext(row, "Kind", k->kind[0] ? k->kind : (strcmp(k->id, "keys") ? "lead" : "keys"));
}

static void make_mixer(const kmix_row *rows, int n) {
    uint64_t root = call4(GAME_ROOT_GET, 0, 0, 0, 0, 0), db = 0;
    if (!root)
        return;
    call4(GAME_DATABASE, 2, (uintptr_t)&db, root, 0, 0);
    uint64_t entries = jfind(db, "UI.Menus.Entries"), game_mixer = jfind(entries, "MixerMenu");
    uint64_t menu = jfind(entries, MIXER_STAGE);
    if (!menu && entries && game_mixer) {
        menu = jobject(entries, MIXER_STAGE);
        uint64_t controller = jobject(menu, "Controller"), game_view = jfind(game_mixer, "View");
        jtext(controller, "ClassName", "MenuButtonsList");
        jtext(controller, "Id", MIXER_STAGE);
        jtext(controller, "Alias", MIXER_ALIAS);
        jtext(controller, "BackStage", MENU_STAGE);
        jput_copy(controller, "Childs", jfind(game_mixer, "Controller.Childs"));
        uint64_t view = jobject(menu, "View");
        jtext(view, "MovieName", "MixerMenu");
        jput_copy(view, "ItemTemplate", jfind(game_view, "ItemTemplate"));
        jput_copy(view, "ChangeTemplate", jfind(game_view, "ChangeTemplate"));
        jput_copy(view, "StatesTemplate", jfind(game_view, "StatesTemplate"));
        uint64_t definition = jobject(view, "Definition");
        jtext(definition, "Title", "TONE MIXER");
        jtext(definition, "SubTitle", "RETURN: MUTE OR UNMUTE");
        jput_copy(menu, "Transitions", jfind(game_mixer, "Transitions"));
    }
    uint64_t buttons = jobject(jfind(menu, "View.Definition"), "Buttons");  // (a new one: the rows as they are now)
    for (int i = 0; i < n && buttons; i++) {
        if (!strcmp(rows[i].kind, "music") || !strcmp(rows[i].kind, "all") || !strncmp(rows[i].kind, "drums:", 6))
            continue;  // (the new mixer's own; drums not made yet: its pad makes them)
        char label[sizeof rows[i].label + 10];
        label_of(&rows[i], label, sizeof label);
        uint64_t row = jbutton(buttons, rows[i].id, label, i, NULL);
        jtext(row, "Component", "RSSlider");
        jnumber(row, "InitialValue", rows[i].value);
        jkey k = key_of("AcceptedRange");
        uint64_t range = 0;
        call4(JSON_SET_ARRAY, 3, (uintptr_t)&range, row, (uintptr_t)&k, 0);
        call4(JSON_KEY_FREE, 1, (uintptr_t)&k, 0, 0, 0);
        if (range) {
            jarray_number(range, 0.0);
            jarray_number(range, 100.0);
        }
        ref_slot(range, 1);
        if (i == 0)
            jbool(jobject(row, "States"), "Default", 1);  // (the row focused first)
        g_kmix_shown[i] = rows[i].value;
        g_kmix_shown_muted[i] = rows[i].muted;
    }
    uint64_t mixer = entries ? jfind(entries, MIXER2_STAGE) : 0;
    if (!mixer && entries && menu) {  // (the new mixer: the TONE MIXER's entry, on our movie)
        mixer = jobject(entries, MIXER2_STAGE);
        uint64_t controller = jobject(mixer, "Controller");
        jtext(controller, "ClassName", "MenuButtonsList");
        jtext(controller, "Id", MIXER2_STAGE);
        jtext(controller, "Alias", MIXER2_ALIAS);
        jtext(controller, "BackStage", MENU_STAGE);
        jput_copy(controller, "Childs", jfind(menu, "Controller.Childs"));
        jput_copy(mixer, "View", jfind(menu, "View"));
        jtext(jfind(mixer, "View"), "MovieName", MIXER_MOVIE);
        jtext(jfind(mixer, "View.Definition"), "Title", "");  // (the TONE MIXER's: the movie has its own)
        jtext(jfind(mixer, "View.Definition"), "SubTitle", "");
        jput_copy(mixer, "Transitions", jfind(menu, "Transitions"));
    }
    uint64_t columns = mixer ? jobject(jfind(mixer, "View.Definition"), "Buttons") : 0;  // (its rows, as now)
    for (int i = 0, parts = 0; i < n && columns; i++) {
        int column = mixer_column(&rows[i], &parts);
        if (column < 0)
            continue;
        uint64_t row = jbutton(columns, rows[i].id, rows[i].label, column, NULL);
        mixer_row(row, &rows[i]);
        if (column == 0)
            jbool(jobject(row, "States"), "Default", 1);
    }
    if (!buttons)
        fprintf(stderr, LOG_PREFIX "the TONE MIXER not made: the game's menus have no MixerMenu\n");
    ref_slot(db, 1);
}

// (The game's thread.) One of our screens, while it's open: its live menu, found by its alias; 0 if it isn't
static uintptr_t screen_of(const char *name) {
    uintptr_t at_ui = ui(), service = at_ui ? *(uintptr_t *)(at_ui + UI_SERVICE) : 0;
    if (!service)
        return 0;
    struct {
        char text[16];
        char *end;
        void *cap;
    } alias;  // (a game string: inside it, while short)
    memset(&alias, 0, sizeof alias);
    snprintf(alias.text, sizeof alias.text, "%s", name);
    alias.end = alias.text + strlen(alias.text);
    alias.cap = &alias.end;
    uintptr_t menu = (uintptr_t)call4(UI_FIND_CONTROLLER, 2, service, (uintptr_t)&alias, 0, 0);
    uint64_t class = 0;
    return menu && peek(menu, &class, sizeof class) && class == g_slide + LIST_CLASS ? menu : 0;
}

// A slider of a list menu, by its ID (its row's); 0 if there's none
static uintptr_t slider_of(uintptr_t menu, const char *id) {
    uintptr_t names[2], keys[2];
    if (!peek(menu + LIST_NAMES, names, sizeof names) || !peek(menu + LIST_KEYS, keys, sizeof keys) ||
        names[1] < names[0] || (names[1] - names[0]) / NAME_SIZE > 64)
        return 0;
    for (uintptr_t i = 0; i < (names[1] - names[0]) / NAME_SIZE; i++) {
        char name[KEY_MOST];
        if (game_string(names[0] + i * NAME_SIZE, name) != 0 || strcmp(name, id))
            continue;
        uint64_t xmm0 = 0, class = 0, args[2] = {menu + LIST_MAP, keys[0] + i * NAME_SIZE};
        if (g_call_guest(g_slide + MAP_FIND, args, 2, NULL, 0, &xmm0) == menu + LIST_MAP)
            return 0;
        uintptr_t at = (uintptr_t)g_call_guest(g_slide + MAP_AT, args, 2, NULL, 0, &xmm0), slider = 0;
        return at && peek(at, &slider, sizeof slider) && slider && peek(slider, &class, sizeof class) &&
                       class == g_slide + SLIDER_CLASS ? slider : 0;
    }
    return 0;
}

// (The game's thread: MenuButtonsList's press, ours in its place.) Return on a TONE MIXER row: its mute
// turned over here at once (its value), and for rs-keylights to turn over too (a sound as the game's own rows make);
// any other press the game's (OnSelect: our screens' rows that open one). Not the TONE MIXER's: a click on a slider,
// to drag it, is a press too.
static uint64_t list_press(uint64_t menu, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4, uint64_t a5) {
    char alias[KEY_MOST], path[KEY_MOST];
    int by_return = g_return_down && g_frames - g_return_frame <= RETURN_FRAMES;  // (a click or a drag on a slider is
    g_return_down = 0;                                                          // a press too: not a mute)
    if (by_return && game_string((uintptr_t)menu + LIST_ALIAS, alias) == 0 && !strcmp(alias, MIXER_ALIAS) &&
        game_string((uintptr_t)menu + LIST_PRESSED, path) == 0 && !strncasecmp(path, "buttons.", 8)) {
        char *end = strrchr(path, '.');
        if (end && !strcasecmp(end, ".states")) {
            *end = 0;
            pthread_mutex_lock(&g_lock);
            int found = 0;
            for (int i = 0; i < g_kmix_n && !found; i++)
                if ((found = !strcasecmp(g_kmix[i].id, path + 8))) {
                    g_kmix[i].muted = !g_kmix[i].muted;  // (shown so at once; rs-keylights' rows say it next)
                    g_kmix_gen++;
                }
            size_t at = strlen(g_kmixed);
            if (found && at + strlen(path + 8) + 7 < sizeof g_kmixed)
                snprintf(g_kmixed + at, sizeof g_kmixed - at, " %s=mute", path + 8);
            pthread_mutex_unlock(&g_lock);
            if (found) {
                call4(UI_PLAY_SOUND, 1, (uintptr_t)"Nav_Select", 0, 0, 0);
                return 0;
            }
        }
    }
    uint64_t xmm0 = 0, args[6] = {menu, a1, a2, a3, a4, a5};
    return g_call_guest(g_list_press, args, 6, NULL, 0, &xmm0);
}

// --- TONES: each part's tone, Left/Right stepping it -------------------------------------------------------------
// rs-keylights sends its rows ("ktones ID,LABEL,VALUE;...": the tone each part plays); off the screen its entry is
// made (again) from them, a settings list (ADV DISPLAY SETTINGS' look: its value the tone), and on it a value changed
// is shown again.
// Left or Right on a row (menu_arrow, from the input hook) asks rs-keylights to step its tone, as the Launchkey's
// tone knobs do: its name comes back to show.
#define MENU_FOCUS 0x80     // a menu's focused control (a slider's screen; a list's rows aren't controls), its ID (a game
#define CONTROL_NAME 0x28   // string) at CONTROL_NAME
#define MIXER_STEP 5.0f     // percent: Left/Right on a TONE MIXER slider
#define TONES_HELP "Left/Right: the tone a step back or on, as the Launchkey's tone knobs step."
typedef struct {
    char id[16], label[40], value[48];
} ktone_row;
static ktone_row g_ktone[KMIX_MOST];  // (locked) as rs-keylights sent them last
static int g_ktone_n;
static unsigned g_ktone_gen;  // (locked)
static unsigned g_ktone_built, g_ktone_shown;  // (the game's thread) the rows its entry and its open screen have

// "ktones ID,LABEL,VALUE;...": its rows, kept; 0, or -1 if it isn't one
static int ktones_command(const char *text) {
    ktone_row rows[KMIX_MOST];
    int n = 0;
    for (const char *at = text + 7; *at && n < KMIX_MOST;) {
        const char *end = strchr(at, ';');
        size_t length = end ? (size_t)(end - at) : strlen(at);
        char row[128];
        if (length >= sizeof row)
            return -1;
        memcpy(row, at, length);
        row[length] = 0;
        char *label = strchr(row, ','), *value = label ? strchr(label + 1, ',') : NULL;
        if (!label || !value || label == row || label - row >= (long)sizeof rows[n].id)
            return -1;
        *label++ = 0, *value++ = 0;
        snprintf(rows[n].id, sizeof rows[n].id, "%s", row);
        snprintf(rows[n].label, sizeof rows[n].label, "%s", label);
        snprintf(rows[n].value, sizeof rows[n].value, "%s", value);
        n++;
        at = end ? end + 1 : at + length;
    }
    pthread_mutex_lock(&g_lock);
    if (n != g_ktone_n || memcmp(rows, g_ktone, sizeof rows[0] * (size_t)n)) {
        memcpy(g_ktone, rows, sizeof rows[0] * (size_t)n);
        g_ktone_n = n;
        g_ktone_gen++;
    }
    pthread_mutex_unlock(&g_lock);
    return 0;
}

static void tones_row(uint64_t row, const ktone_row *k) {
    jtext(row, "CurrentSettingText", "CURRENT SETTING:");
    jtext(row, "CurrentSettingValue", k->value);
}

// (The game's thread.) The TONES' entry made (again) from the rows
static void make_tones(const ktone_row *rows, int n) {
    uint64_t root = call4(GAME_ROOT_GET, 0, 0, 0, 0, 0), db = 0;
    if (!root)
        return;
    call4(GAME_DATABASE, 2, (uintptr_t)&db, root, 0, 0);
    uint64_t entries = jfind(db, "UI.Menus.Entries"), look = jfind(entries, "AdvancedDisplaySettings");
    uint64_t menu = jfind(entries, TONES_STAGE);
    if (!menu && entries && look) {
        menu = jobject(entries, TONES_STAGE);
        uint64_t controller = jobject(menu, "Controller"), look_view = jfind(look, "View");
        jtext(controller, "ClassName", "MenuButtonsList");
        jtext(controller, "Id", TONES_STAGE);
        jtext(controller, "Alias", TONES_ALIAS);
        jtext(controller, "BackStage", MENU_STAGE);
        jput_copy(controller, "Childs", jfind(look, "Controller.Childs"));
        uint64_t view = jobject(menu, "View");
        jtext(view, "MovieName", "DisplaySettings");
        jput_copy(view, "ItemTemplate", jfind(look_view, "ItemTemplate"));
        jput_copy(view, "ChangeTemplate", jfind(look_view, "ChangeTemplate"));
        jput_copy(view, "StatesTemplate", jfind(look_view, "StatesTemplate"));
        jtext(jobject(view, "Definition"), "Title", "TONES");
        jput_copy(menu, "Transitions", jfind(look, "Transitions"));
    }
    uint64_t buttons = jobject(jfind(menu, "View.Definition"), "Buttons");
    for (int i = 0; i < n && buttons; i++) {
        uint64_t row = jbutton(buttons, rows[i].id, rows[i].label, i, NULL);
        jtext(row, "Description", TONES_HELP);
        if (i == 0)
            jbool(jobject(row, "States"), "Default", 1);
        tones_row(row, &rows[i]);
    }
    if (!buttons)
        fprintf(stderr, LOG_PREFIX "TONES not made: the game's menus have no AdvancedDisplaySettings\n");
    ref_slot(db, 1);
}

// (The game's thread, each frame.) Off its screen, TONES made again as its rows change; on it, its values shown again
static void tones_screen(const char *screen) {
    ktone_row rows[KMIX_MOST];
    pthread_mutex_lock(&g_lock);
    int n = g_ktone_n;
    unsigned gen = g_ktone_gen;
    memcpy(rows, g_ktone, sizeof rows[0] * (size_t)n);
    pthread_mutex_unlock(&g_lock);
    if (strcmp(screen, TONES_STAGE)) {
        if (gen != g_ktone_built) {
            make_tones(rows, n);
            g_ktone_built = g_ktone_shown = gen;
        }
        return;
    }
    uintptr_t menu = screen_of(TONES_ALIAS);
    if (!menu || gen == g_ktone_shown || *(int32_t *)(menu + LIST_STATE) != 0x12)
        return;  // (idle: its data sent again, its values as they are now)
    uint64_t data = *(uint64_t *)(menu + LIST_BUTTONS);
    for (int i = 0; i < n && data; i++) {
        uint64_t row = jfind(data, rows[i].id);
        if (row)
            tones_row(row, &rows[i]);
    }
    *(int32_t *)(menu + LIST_STATE) = 0xf;
    g_ktone_shown = gen;
}

// The focused row of one of our screens, of these IDs: the list's focused path ("Buttons.<ID>.States", what a press
// acts on: the list keeps it as the focus moves), its focused control's (a slider's screen), or the row whose
// States.Focus is on; its place in ids, or -1
static int focused_row(uintptr_t menu, char ids[][16], int n) {
    char id[KEY_MOST], path[KEY_MOST];
    uint64_t focus = 0;
    if (game_string(menu + LIST_PRESSED, path) == 0 && !strncasecmp(path, "buttons.", 8)) {
        char *end = strrchr(path, '.');
        if (end && !strcasecmp(end, ".states")) {
            *end = 0;
            for (int i = 0; i < n; i++)
                if (!strcasecmp(ids[i], path + 8))
                    return i;
        }
    }
    if (peek(menu + MENU_FOCUS, &focus, sizeof focus) && focus && game_string((uintptr_t)focus + CONTROL_NAME, id) == 0)
        for (int i = 0; i < n; i++)
            if (!strcmp(ids[i], id))
                return i;
    uint64_t data = *(uint64_t *)(menu + LIST_BUTTONS);
    for (int i = 0; i < n && data; i++)
        if (jget_bool(jfind(jfind(data, ids[i]), "States"), "Focus"))
            return i;
    return -1;
}

// (The game's thread: a key down, in the input hook.) Left or Right on one of our screens: on a TONES row its tone a
// step back or on, for rs-keylights; on a TONE MIXER slider MIXER_STEP down or up (seen there as a drag is, next
// frame); each with a sound as the game's lists make. Here, not in the screens' input: the keys reach the game's
// movies (DisplaySettings, MixerMenu), which keep the arrows, and our screens' input never sees them.
static void menu_arrow(int step) {
    char screen[sizeof g_screen], ids[KMIX_MOST][16];
    pthread_mutex_lock(&g_lock);
    memcpy(screen, g_screen, sizeof screen);
    int tones = !strcmp(screen, TONES_STAGE), mixer = !strcmp(screen, MIXER_STAGE), n = 0;
    for (; (tones || mixer) && n < (tones ? g_ktone_n : g_kmix_n); n++)
        memcpy(ids[n], tones ? g_ktone[n].id : g_kmix[n].id, sizeof ids[n]);
    pthread_mutex_unlock(&g_lock);
    uintptr_t menu = tones ? screen_of(TONES_ALIAS) : mixer ? screen_of(MIXER_ALIAS) : 0;
    if (!menu)
        return;
    int at = focused_row(menu, ids, n);
    uintptr_t slider = mixer && at >= 0 ? slider_of(menu, ids[at]) : 0;
    if (tones && at >= 0) {
        pthread_mutex_lock(&g_lock);
        size_t end = strlen(g_kmixed);
        if (end + strlen(ids[at]) + 10 < sizeof g_kmixed)
            snprintf(g_kmixed + end, sizeof g_kmixed - end, " %s=tone:%d", ids[at], step);
        pthread_mutex_unlock(&g_lock);
    } else if (slider) {
        float now = *(float *)(slider + SLIDER_VALUE) + step * MIXER_STEP;
        set_slider(slider, now < 0.0f ? 0.0f : now > 100.0f ? 100.0f : now);
    } else {
        static int said;
        if (!said++)
            fprintf(stderr, LOG_PREFIX "Left/Right on %s: no focused row found\n", screen);
        return;
    }
    call4(UI_PLAY_SOUND, 1, (uintptr_t)(step < 0 ? "Nav_Up" : "Nav_Down"), 0, 0, 0);
}

// (The game's thread: MenuButtonsList's input, ours in its place.) On the new mixer, the pointer and the mouse's button
// noted for its movie (the game keeps them from its movies: the menu's input has them, in the game's pixels; a click:
// 0 down, 1 up), and everything the game's as before
#define LIST_INPUT_SLOT 18
#define INPUT_POINTER 0x22  // (action: the pointer moved; x, y)
#define INPUT_CLICK 0x1f    // (action: the mouse's button; up: 0 down, 1 up; x, y)
static uint64_t g_list_input;  // the game's input of MenuButtonsList, while ours is in its place (0: it isn't)
static uint64_t list_input(uint64_t menu, uint64_t source, uint64_t action, uint64_t up, uint64_t x, uint64_t y,
                           uint64_t s1, uint64_t s2) {
    char alias[KEY_MOST];
    if ((action == INPUT_POINTER || action == INPUT_CLICK) && game_string((uintptr_t)menu + LIST_ALIAS, alias) == 0 &&
        !strcmp(alias, MIXER2_ALIAS)) {
        g_pointer_x = (int)x, g_pointer_y = (int)y;
        if (action == INPUT_CLICK && g_mouse_n < (int)sizeof g_mouse)
            g_mouse[g_mouse_n++] = (int)up == 0;
    }
    uint64_t xmm0 = 0, args[8] = {menu, source, action, up, x, y, s1, s2};
    return g_call_guest(g_list_input, args, 8, NULL, 0, &xmm0);
}

// (The game's thread, once.) Ours in MenuButtonsList's press slot (only our screens are of that class), while the
// game's own is there
static void put_list_press(void) {
    uint64_t *slot = (uint64_t *)(uintptr_t)(g_slide + LIST_CLASS + 8 * LIST_PRESS_SLOT);
    if (!g_list_press && *slot >= g_slide + 0x100000000 && *slot < g_slide + 0x102000000) {
        g_list_press = *slot;
        *slot = (uint64_t)(uintptr_t)list_press;
    }
    uint64_t *input = (uint64_t *)(uintptr_t)(g_slide + LIST_CLASS + 8 * LIST_INPUT_SLOT);
    if (!g_list_input && *input >= g_slide + 0x100000000 && *input < g_slide + 0x102000000) {
        g_list_input = *input;
        *input = (uint64_t)(uintptr_t)list_input;
    }
}

// The game's own press in its place again (riffloop stopped: its code goes)
static void take_list_press(void) {
    uint64_t *slot = (uint64_t *)(uintptr_t)(g_slide + LIST_CLASS + 8 * LIST_PRESS_SLOT);
    if (g_list_press && *slot == (uint64_t)(uintptr_t)list_press)
        *slot = g_list_press;
    g_list_press = 0;
    uint64_t *input = (uint64_t *)(uintptr_t)(g_slide + LIST_CLASS + 8 * LIST_INPUT_SLOT);
    if (g_list_input && *input == (uint64_t)(uintptr_t)list_input)
        *input = g_list_input;
    g_list_input = 0;
}

// (The game's thread, each frame.) Off its screen, the TONE MIXER made again as the rows change; on it, its sliders
// moved to values sent, the ones moved here kept for rs-keylights, and its labels shown again as a mute changes
// --- the new mixer: our movie (movies/rskeys_mixer), the Launchkey's mixer page -----------------------------------
// Its rows are the TONE MIXER's (kmix), in its entry's data as a column each (mixer_column, mixer_row); the movie draws
// them, and takes the keys and the mouse (its buttons told it here: RskMouse); what's done in it riffloop asks for each
// frame, a change at a time (RskTake: "ID=PERCENT", "ID=mute", "ID=lights"), for rs-keylights' kmixed.
#define MENU_INVOKE_STRING 0x1003268e0  // (gstr *out, menu, gstr *function, gstr *argument): one of its movie's root
                                        // functions called with a string, its string result in out
#define MENU_HANDLE 0x188               // a menu's movie (its handle: 0 or less, none yet)
#define GET_RESOLUTION 0x1008bb850      // (int *w, int *h): the game's resolution
#define TAKEN_MOST 16                   // changes asked for in a frame, at most
typedef struct {  // the game's string: 16 bytes in its own place (while cap is &end), else a pointer to them
    char buf[16];
    char *end;
    void *cap;
} gstr;
static unsigned g_mixer2_shown;  // (the game's thread) the rows' generation its movie was sent last

static void gstr_set(gstr *s, const char *text) {  // (15 bytes at most: in its own place, nothing to free)
    size_t n = strlen(text) < 15 ? strlen(text) : 15;
    memset(s, 0, sizeof *s);
    memcpy(s->buf, text, n);
    s->end = s->buf + n;
    s->cap = &s->end;
}

// (The game's thread.) A root function of a menu's movie called with a string (15 bytes at most each way); its result
// in out (KEY_MOST); 0, or -1 if there's none
static int movie_call(uintptr_t menu, const char *function, const char *argument, char *out) {
    gstr result, name, arg;
    gstr_set(&result, "");
    gstr_set(&name, function);
    gstr_set(&arg, argument);
    uint64_t xmm0 = 0, args[4] = {(uint64_t)(uintptr_t)&result, menu, (uint64_t)(uintptr_t)&name, (uint64_t)(uintptr_t)&arg};
    g_call_guest(g_slide + MENU_INVOKE_STRING, args, 4, NULL, 0, &xmm0);
    if (result.cap != (void *)&result.end) {  // (longer than its own place: the game's memory, left)
        static int said;
        if (!said++)
            fprintf(stderr, LOG_PREFIX "%s gave more than 15 bytes back\n", function);
    }
    return game_string((uintptr_t)&result, out);
}

// (The game's thread, each frame.) On the new mixer: its rows' data as they are now (when they change, its movie told:
// OnChange), the mouse's buttons told it, and what's been done in it taken for rs-keylights
static void mixer2_screen(const char *screen, const kmix_row *rows, int n, unsigned gen) {
    if (strcmp(screen, MIXER2_STAGE)) {
        g_mouse_n = 0;
        return;
    }
    uintptr_t menu = screen_of(MIXER2_ALIAS);
    int32_t handle = 0;
    if (!menu || !peek(menu + MENU_HANDLE, &handle, sizeof handle) || handle <= 0 ||
        *(int32_t *)(menu + LIST_STATE) != 0x12)
    {
        static unsigned told;
        if (g_frames - told >= 120) {
            told = g_frames;
            fprintf(stderr, LOG_PREFIX "new mixer: not idle (state 0x%x, movie %d)\n",
                    menu ? *(int32_t *)(menu + LIST_STATE) : -1, handle);
        }
        g_movie_keys_n = g_mouse_n = 0;
        return;  // (not idle: its movie loading, or busy with what it was sent)
    }
    if (gen != g_mixer2_shown) {
        uint64_t data = *(uint64_t *)(menu + LIST_BUTTONS);
        for (int i = 0; i < n && data; i++) {
            uint64_t row = jfind(data, rows[i].id);
            if (row)
                mixer_row(row, &rows[i]);
        }
        *(int32_t *)(menu + LIST_STATE) = 0xf;
        g_mixer2_shown = gen;
        return;
    }
    char got[KEY_MOST], code[8];
    for (int i = 0; i < g_movie_keys_n; i++) {
        snprintf(code, sizeof code, "%d", g_movie_keys[i]);
        movie_call(menu, "RskKey", code, got);
    }
    g_movie_keys_n = 0;
    if (g_pointer_x >= 0 && (g_pointer_x != g_pointer_told_x || g_pointer_y != g_pointer_told_y || g_mouse_n)) {
        int w = 0, h = 0;  // (the movie's 1280 x 720, scaled to the game's resolution: as its own hit test has it)
        uint64_t xmm0 = 0, args[2] = {(uint64_t)(uintptr_t)&w, (uint64_t)(uintptr_t)&h};
        g_call_guest(g_slide + GET_RESOLUTION, args, 2, NULL, 0, &xmm0);
        if (w > 0 && h > 0) {
            char at[16];
            snprintf(at, sizeof at, "%d,%d", g_pointer_x * 1280 / w, g_pointer_y * 720 / h);
            movie_call(menu, "RskPointer", at, got);
            g_pointer_told_x = g_pointer_x, g_pointer_told_y = g_pointer_y;
        }
    }
    for (int i = 0; i < g_mouse_n; i++)
        movie_call(menu, "RskMouse", g_mouse[i] ? "1" : "0", got);
    g_mouse_n = 0;
    static unsigned told;  // (once a second: what its movie says of the pointer, beside the game's)
    if (g_frames - told >= 60) {
        told = g_frames;
        int called = movie_call(menu, "RskDebug", "", got);
        fprintf(stderr, LOG_PREFIX "new mixer: its movie's pointer %s, the game's %d,%d\n",
                called == 0 ? got : "(no answer)", g_pointer_x, g_pointer_y);
    }
    char taken[sizeof g_kmixed] = "";
    for (int i = 0; i < TAKEN_MOST && movie_call(menu, "RskTake", "", got) == 0 && got[0]; i++) {
        size_t at = strlen(taken);
        if (at + strlen(got) + 2 < sizeof taken)
            snprintf(taken + at, sizeof taken - at, " %s", got);
    }
    if (taken[0]) {
        pthread_mutex_lock(&g_lock);
        size_t at = strlen(g_kmixed);
        if (at + strlen(taken) < sizeof g_kmixed)
            memcpy(g_kmixed + at, taken, strlen(taken) + 1);
        pthread_mutex_unlock(&g_lock);
    }
}

static void tone_mixer(const char *screen) {
    kmix_row rows[KMIX_MOST];
    pthread_mutex_lock(&g_lock);
    int n = g_kmix_n;
    unsigned gen = g_kmix_gen;
    memcpy(rows, g_kmix, sizeof rows[0] * (size_t)n);
    pthread_mutex_unlock(&g_lock);
    if (strcmp(screen, MIXER_STAGE))
        g_mixer_frames = 0;
    mixer2_screen(screen, rows, n, gen);
    if (!strcmp(screen, MIXER2_STAGE))
        return;
    if (strcmp(screen, MIXER_STAGE)) {
        if (gen != g_kmix_built) {
            make_mixer(rows, n);
            g_kmix_built = g_kmix_shown_gen = gen;
        }
        return;
    }
    uintptr_t menu = screen_of(MIXER_ALIAS);
    if (!menu)
        return;
    // Opened again, the game keeps its sliders (their controller, by its alias) but its movie starts with every
    // handle at 0, and nothing of MenuButtonsList's tells it otherwise: each slider set to the volume it has, a few
    // times while the movie loads
    int frames = ++g_mixer_frames;
    int place = frames == 1 || frames == 2 || frames == 5 || frames == 10 || frames == 20 || frames == 30;
    for (int i = 0; i < n && frames == 1; i++) {
        g_kmix_shown[i] = rows[i].value;
        g_kmix_moved_at[i] = -MIXER_HOLD, g_kmix_held[i] = 0;
    }
    char moved[sizeof g_kmixed] = "";
    for (int i = 0; i < n; i++) {
        uintptr_t slider = slider_of(menu, rows[i].id);
        if (!slider)
            continue;
        float now = *(float *)(slider + SLIDER_VALUE);
        if (place) {
            if (gen != g_kmix_shown_gen)  // (and sent now: as sent)
                g_kmix_shown[i] = rows[i].value;
            set_slider(slider, g_kmix_shown[i]);
        } else if (fabsf(now - g_kmix_shown[i]) >= 0.5f) {  // (moved here)
            g_kmix_shown[i] = now;
            g_kmix_moved_at[i] = frames;
            size_t at = strlen(moved);
            snprintf(moved + at, sizeof moved - at, " %s=%.1f", rows[i].id, now);
        } else if (gen != g_kmix_shown_gen || g_kmix_held[i]) {  // (sent: moved there; not while it's being moved
            // here, when what comes back is behind it: a held arrow, a drag)
            int holding = frames - g_kmix_moved_at[i] < MIXER_HOLD;
            if (!holding && fabsf(rows[i].value - g_kmix_shown[i]) >= 0.5f) {
                set_slider(slider, rows[i].value);
                g_kmix_shown[i] = rows[i].value;
            }
            g_kmix_held[i] = holding;
        }
    }
    for (int i = 0; i < n && gen != g_kmix_shown_gen; i++)
        if (rows[i].muted != g_kmix_shown_muted[i])
            g_kmix_relabel = 1;
    g_kmix_shown_gen = gen;
    if (g_kmix_relabel && *(int32_t *)(menu + LIST_STATE) == 0x12) {  // (idle: its data sent again, labels and all,
        // each slider's value as it is now, not as it opened)
        uint64_t data = *(uint64_t *)(menu + LIST_BUTTONS);
        for (int i = 0; i < n && data; i++) {
            uint64_t row = jfind(data, rows[i].id);
            uintptr_t slider = slider_of(menu, rows[i].id);
            char label[sizeof rows[i].label + 10];
            label_of(&rows[i], label, sizeof label);
            jtext(row, "Label", label);
            if (slider)
                jnumber(row, "InitialValue", *(float *)(slider + SLIDER_VALUE));
            g_kmix_shown_muted[i] = rows[i].muted;
        }
        *(int32_t *)(menu + LIST_STATE) = 0xf;
        g_kmix_relabel = 0;
    }
    if (moved[0]) {
        pthread_mutex_lock(&g_lock);
        size_t at = strlen(g_kmixed);
        if (at + strlen(moved) < sizeof g_kmixed)
            memcpy(g_kmixed + at, moved, strlen(moved) + 1);
        pthread_mutex_unlock(&g_lock);
    }
}

// Once a frame, on the game's thread: the game's screen seen (paused or resumed, if asked, on the screen for it); the
// song's table with the range as phrases of their own (made again as it moves, or another song plays), or as it was
// Our menus' movies (Scaleform, made from the game's own with our scripts): opened from MOVIE_DIR in the game folder
// when the game opens gfxassets/views/<name>.gfx, as RS Re-ARMed's overlay and rearmed-mods' movies are. Each under a
// movie the game has but no menu of its uses: the game looks a movie up in its archives' files before it opens it,
// so a name of our own never gets as far as being opened (and its menu waits for it for good)
static const struct {
    const char *borrowed, *ours;  // the game's movie name (a menu's MovieName), and our file's
} OUR_MOVIES[] = {{"las_songoptionsphraseselect", "rskeys_mixer"}};

// (The game's thread: FrontEnd_OpenFile's pre hook.) One of our movies asked for (the game asks for
// "data\\gfxassets\\views\\<name>.gfx": its own folders, backslashes): ours, from the game folder, through the same
// function (its stream given back: the original not run); when ours can't be opened, the game's own movie of that
// name is (a movie that doesn't load leaves its menu waiting for good)
static int open_pre(void *c, void *user) {
    (void)user;
    guest_regs *g = c;
    const char *path = (const char *)(uintptr_t)g->r[RSI];
    char seen[160];
    size_t n = path ? strlen(path) : 0;
    if (!g_call_guest || n < 4 || n >= sizeof seen)
        return 0;
    for (size_t k = 0; k <= n; k++)
        seen[k] = path[k] == '\\' ? '/' : (char)tolower((unsigned char)path[k]);
    static int told;
    if (told < 12 && strstr(seen, ".gfx") && ++told)  // (the first movies opened, to see the hook works)
        fprintf(stderr, LOG_PREFIX "a movie opened: %s\n", path);
    for (size_t i = 0; i < sizeof OUR_MOVIES / sizeof OUR_MOVIES[0]; i++) {
        char want[96];
        size_t w = (size_t)snprintf(want, sizeof want, "gfxassets/views/%s.gfx", OUR_MOVIES[i].borrowed);
        if (n < w || strcmp(seen + n - w, want) || (n > w && seen[n - w - 1] != '/'))
            continue;
        static char ours[sizeof OUR_MOVIES / sizeof OUR_MOVIES[0]][96];
        snprintf(ours[i], sizeof ours[i], MOVIE_DIR "/%s.gfx", OUR_MOVIES[i].ours);
        uint64_t xmm0 = 0, args[2] = {g->r[RDI], (uint64_t)(uintptr_t)ours[i]};
        uint64_t out = g_call_guest(g_slide + FRONTEND_OPEN_FILE, args, 2, NULL, 0, &xmm0);
        uint64_t stream = out ? *(uint64_t *)(uintptr_t)out : 0;
        fprintf(stderr, LOG_PREFIX "%s asked for: %s\n", path, stream ? ours[i] : "ours can't be opened, the game's");
        if (!stream)
            return 0;
        g->r[0] = out;  // (the result, and the return address popped: the call done here)
        g->r[RSP] += 8;
        return 1;
    }
    if (strstr(seen, "rskeys"))
        fprintf(stderr, LOG_PREFIX "%s asked for: not one of ours\n", path);
    return 0;
}

static int frame_pre(void *c, void *user) {
    (void)c, (void)user;
    g_frames++;
    char screen[sizeof g_screen];
    screen_name(screen, sizeof screen);
    // The game's own functions are called only once it shows a screen: as it starts, its settings and the rest exist
    // before they're made (Riff Repeater's speed asked for then crashes it; a page asking riffloop's status, which
    // reads it, as the game starts did)
    int ready = screen[0] != 0 && g_call_guest;
    pthread_mutex_lock(&g_lock);
    memcpy(g_screen, screen, sizeof g_screen);
    int to_pause = g_to_pause && ready, to_resume = g_to_resume && ready, key = -1;
    g_to_pause = g_to_resume = 0;
    float music_to = ready ? g_music_to : -1.0f;  // (kept for once it's ready)
    int music_asked = ready && (g_music_asked || music_to >= 0.0f);
    if (to_resume && ends_with(screen, "_Pause") && key_waiting(ESCAPE) == 0)
        fprintf(stderr, LOG_PREFIX "resumed (Escape on %s)\n", screen);
    if (g_key_down < 0 && g_keys_waiting && ready) {  // (one at a time: pressed a frame, then let go)
        key = g_keys[0];
        memmove(g_keys, g_keys + 1, sizeof g_keys[0] * (size_t)--g_keys_waiting);
    }
    pthread_mutex_unlock(&g_lock);
    if (g_key_down >= 0) {
        type(g_key_down, KEY_UP);
        g_key_down = -1;
    } else if (key >= 0) {
        type(key, KEY_DOWN);
        g_key_down = key;
    }
    if (ready && !g_menus)
        g_menus = make_menus() ? 1 : -1;
    if (ready && g_menus == 1) {
        put_list_press();
        tone_mixer(screen);
        tones_screen(screen);
    }
    if (to_pause)
        pause_song();
    if (music_to >= 0.0f) {
        set_music(music_to);
        if (!strcmp(screen, MIXER_SCREEN))
            show_in_mixer(music_to);
    }
    float music_now = music_asked ? music() : -1.0f;
    pthread_mutex_lock(&g_lock);
    if (music_asked) {
        g_music = music_now, g_music_asked = 0;
        if (g_music_to == music_to)  // (not set again meanwhile)
            g_music_to = -1.0f;
    }
    int to_focus = g_to_focus && ready && !strcmp(screen, SONG_LIST_SCREEN);
    char focus_to[KEY_MOST];
    memcpy(focus_to, g_focus_to, sizeof focus_to);
    g_to_focus = 0;
    pthread_mutex_unlock(&g_lock);
    if (to_focus)
        focus_song(focus_to);
    pthread_mutex_lock(&g_lock);
    // (Riff Repeater's controller, else one found in memory: so the range is made, and picked, before Riff Repeater's
    // menu first opens in a song, not only once it has asked for its speed)
    uintptr_t ctl = playback(), song = ctl ? *(uintptr_t *)(ctl + SONG) : 0, first;
    if (song && !phrases_of(song, &first))
        song = 0;
    if (!g_on || !song) {
        if (g_song && (!g_on || (song && song != g_song)))
            put_back();
    } else if (song != g_song || *(uint64_t *)song != g_song_class || g_made_a != g_a || g_made_b != g_b) {
        put_back();
        make(song);
    }
    int pick = g_to_pick && ready, first_phrase = g_first, last_phrase = g_last;
    int player = ctl ? *(int32_t *)(ctl + PLAYER) : 0;
    int set = g_to_set && ready, accelerator = g_accelerator, passes = g_passes;
    float speed = g_speed;
    if (ready)  // (asked for before it's ready: done once it is)
        g_to_pick = 0, g_to_set = 0;
    pthread_mutex_unlock(&g_lock);
    if (pick)
        pick_phrases(player, first_phrase, last_phrase);
    if (set)
        set_riff(player, speed, accelerator, passes);
    pthread_mutex_lock(&g_lock);
    int open_riff = 0, not_song = 0;
    if (g_to_riff && ready) {  // (a range made first, so its menu opens on it)
        int made = !g_on || (g_first >= 0 && g_made_a == g_a && g_made_b == g_b && !g_to_pick);
        if (!ends_with(screen, "_Game"))
            g_to_riff = 0, not_song = 1;
        else if (made || ++g_riff_waited > RIFF_WAIT)
            g_to_riff = 0, open_riff = 1;
    }
    pthread_mutex_unlock(&g_lock);
    if (not_song)
        fprintf(stderr, LOG_PREFIX "Riff Repeater not opened: no song playing (%s)\n", screen[0] ? screen : "-");
    if (open_riff)
        open_riff_repeater();
    if ((music_asked || set) && ready && game_settings()) {  // (its speed, whoever set it: its own slider too)
        uint64_t xmm0 = 0, args[2] = {game_settings(), (uint64_t)player};
        float now = 0.0f;
        g_call_guest(g_slide + RIFF_SPEED, args, 2, NULL, 0, &xmm0);
        memcpy(&now, &xmm0, sizeof now);
        static unsigned char switched;  // (not on this stack: the game's code writes it)
        uint64_t asked[3] = {args[0], args[1], (uintptr_t)&switched};
        switched = 0;
        int on = g_call_guest(g_slide + ACCELERATOR, asked, 3, NULL, 0, &xmm0) & 0xff ? switched != 0 : -1;
        pthread_mutex_lock(&g_lock);
        g_accelerator_now = on;
        g_speed_now = now > 0.0f ? now : -1.0f;
        pthread_mutex_unlock(&g_lock);
    }
    pthread_mutex_lock(&g_lock);
    uintptr_t played = playback();
    float t = played ? *(float *)(played + SONG_TIME) : -1.0f;
    pthread_mutex_unlock(&g_lock);
    read_counts(t);
    return 0;
}

static void state(char *out, size_t size) {
    pthread_mutex_lock(&g_lock);
    char loop[48] = "-", seen[48] = "ctl=0", made[24] = "-";
    if (g_on)
        snprintf(loop, sizeof loop, "%.3f,%.3f", g_a, g_b);
    uintptr_t ctl = playback();
    if (ctl)
        snprintf(seen, sizeof seen, "ctl=1 t=%.3f from=%s", *(float *)(ctl + SONG_TIME),
                 ctl == controller() ? "riff" : "scan");
    int riff = g_on && g_first >= 0 && g_made_a == g_a && g_made_b == g_b;
    if (riff)
        snprintf(made, sizeof made, "%d-%d", g_first + 1, g_last + 1);
    char music_said[24] = "-";
    float level = g_music_to >= 0.0f ? g_music_to : g_music;  // (being set: as it will be)
    if (level >= 0.0f)
        snprintf(music_said, sizeof music_said, "%g", level);
    g_music_asked = 1;  // (read again on the game's thread, for the answer after)
    snprintf(out, size, "riffloop hook=%d riff=%d loop=%s %s phrases=%s speed=%g accel=%d passes=%d screen=%s keys=%d "
             "music=%s", g_hooked, riff, loop, seen, made, g_to_set || g_speed_now < 0.0f ? g_speed : g_speed_now,
             g_to_set || g_accelerator_now < 0 ? g_accelerator : g_accelerator_now, g_passes,
             g_screen[0] ? g_screen : "-", g_keys_waiting, music_said);
    pthread_mutex_unlock(&g_lock);
}

// A command (see the top), applied; 0, or -1 if it isn't one
static int command(const char *text) {
    float a, b;
    char extra;
    if (sscanf(text, "loop %f %f %c", &a, &b, &extra) == 2) {
        if (!(a >= 0 && b > a))
            return -1;
        pthread_mutex_lock(&g_lock);
        g_on = 1, g_a = a, g_b = b;
        pthread_mutex_unlock(&g_lock);
        return 0;
    }
    if (!strncmp(text, "off", 3)) {
        pthread_mutex_lock(&g_lock);
        g_on = 0;
        pthread_mutex_unlock(&g_lock);
        return 0;
    }
    float speed;
    int passes;
    if (sscanf(text, "speed %f %c", &speed, &extra) == 1) {
        if (!(speed >= 10.0f && speed <= 200.0f))
            return -1;
        pthread_mutex_lock(&g_lock);
        int on_riff = strstr(g_screen, RIFF_SCREENS) != NULL;
        pthread_mutex_unlock(&g_lock);
        if (on_riff)
            slider_named(SPEED_SLIDER, &g_speed_slider);  // (found here, off the game's thread, for it to move as the speed's set)
        pthread_mutex_lock(&g_lock);
        g_speed = speed, g_to_set = 1;
        pthread_mutex_unlock(&g_lock);
        return 0;
    }
    if (!strcmp(text, "accel on") || !strcmp(text, "accel off")) {
        pthread_mutex_lock(&g_lock);
        int on_riff = strstr(g_screen, RIFF_SCREENS) != NULL;
        pthread_mutex_unlock(&g_lock);
        if (on_riff)
            slider_named(ACCELERATOR_SLIDER, &g_accelerator_slider);
        pthread_mutex_lock(&g_lock);
        g_accelerator = !strcmp(text, "accel on"), g_to_set = 1;
        pthread_mutex_unlock(&g_lock);
        return 0;
    }
    if (sscanf(text, "passes %d %c", &passes, &extra) == 1) {
        if (passes < 1 || passes > 20)
            return -1;
        pthread_mutex_lock(&g_lock);
        g_passes = passes, g_to_set = 1;
        pthread_mutex_unlock(&g_lock);
        return 0;
    }
    float level;
    if (sscanf(text, "music %f %c", &level, &extra) == 1) {
        if (!(level >= 0.0f && level <= 100.0f))
            return -1;
        pthread_mutex_lock(&g_lock);
        int on_mixer = !strcmp(g_screen, MIXER_SCREEN);
        pthread_mutex_unlock(&g_lock);
        if (on_mixer)
            mixer_menu();  // (found here, off the game's thread, for it to show the change)
        pthread_mutex_lock(&g_lock);
        g_music_to = level;
        pthread_mutex_unlock(&g_lock);
        return 0;
    }
    if (!strncmp(text, "kmix ", 5))
        return kmix_command(text);
    if (!strncmp(text, "ktones ", 7))
        return ktones_command(text);
    if (!strcmp(text, "riff")) {
        pthread_mutex_lock(&g_lock);
        g_to_riff = 1, g_riff_waited = 0;
        pthread_mutex_unlock(&g_lock);
        return 0;
    }
    if (!strcmp(text, "pause") || !strcmp(text, "resume")) {
        pthread_mutex_lock(&g_lock);
        g_to_pause = !strcmp(text, "pause"), g_to_resume = !g_to_pause;
        pthread_mutex_unlock(&g_lock);
        return 0;
    }
    for (size_t key = 0; !strncmp(text, "key ", 4) && key < sizeof KEYS / sizeof KEYS[0]; key++)
        if (!strcmp(text + 4, KEYS[key].name)) {
            pthread_mutex_lock(&g_lock);
            int waiting = key_waiting((int)key);
            pthread_mutex_unlock(&g_lock);
            return waiting;
        }
    return strncmp(text, "status", 6) ? -1 : 0;
}

#define PROBE_FROM 0x400
#define PROBE_TO 0x700

static void probe(char *out, size_t size) {
    pthread_mutex_lock(&g_lock);
    uintptr_t ctl = playback();
    size_t n = (size_t)snprintf(out, size, "probe ctl=%d", ctl != 0);
    for (int at = PROBE_FROM; ctl && at < PROBE_TO && n < size; at += 4)
        n += (size_t)snprintf(out + n, size - n, " 0x%x=%g", at, *(float *)(ctl + at));
    pthread_mutex_unlock(&g_lock);
}

#define PEEK_MOST 8192

static void ui_objects(char *out, size_t size) {
    uintptr_t at = ui(), screen = 0, menu = 0;
    if (at && (!peek(at + UI_SCREEN, &screen, sizeof screen) || !peek(at + UI_MENU, &menu, sizeof menu)))
        screen = menu = 0;
    snprintf(out, size, "ui at=0x%lx screen=0x%lx menu=0x%lx", (unsigned long)at, (unsigned long)screen,
             (unsigned long)menu);
}

static void peek_command(const char *text, char *out, size_t size) {
    static unsigned char bytes[PEEK_MOST];
    unsigned long long at = 0, n = 0;
    if (sscanf(text, "peek %llx %llu", &at, &n) != 2 || !n || n > PEEK_MOST || !peek((uintptr_t)at, bytes, n)) {
        snprintf(out, size, "peek error");
        return;
    }
    size_t k = (size_t)snprintf(out, size, "peek ");
    for (size_t i = 0; i < n && k + 3 < size; i++, k += 2)
        snprintf(out + k, size - k, "%02x", bytes[i]);
}

// (To find things out.) Where the game's memory has pointers from lo to hi (up to MOST_REFS): what points into
// something
#define MOST_REFS 64
struct ref_search {
    uint64_t lo, hi;
    uintptr_t at[MOST_REFS];
    uint64_t to[MOST_REFS];
    int count;
};

static int refs_in_page(uintptr_t at, const uint64_t *page, size_t size, void *user) {
    struct ref_search *search = user;
    for (size_t i = 0; i < size / 8; i++)
        if (page[i] >= search->lo && page[i] <= search->hi) {
            search->at[search->count] = at + i * 8, search->to[search->count] = page[i];
            if (++search->count == MOST_REFS)
                return 1;
        }
    return 0;
}

static void refs_command(const char *text, char *out, size_t size) {
    static struct ref_search search;
    unsigned long long lo, hi;
    if (sscanf(text, "refs %llx %llx", &lo, &hi) != 2 || lo > hi) {
        snprintf(out, size, "refs error");
        return;
    }
    search.lo = lo, search.hi = hi, search.count = 0;
    each_page(refs_in_page, &search);
    size_t k = (size_t)snprintf(out, size, "refs slide=0x%llx", (unsigned long long)g_slide);
    for (int i = 0; i < search.count && k < size; i++)
        k += (size_t)snprintf(out + k, size - k, " 0x%lx>0x%llx", (unsigned long)search.at[i],
                              (unsigned long long)search.to[i]);
}

// (To find things out.) Where the game's objects of a class are: whatever starts with its table's address
struct obj_search {
    uint64_t want;
    uintptr_t at[MOST_REFS];
    int count;
};

static int objs_in_page(uintptr_t at, const uint64_t *page, size_t size, void *user) {
    struct obj_search *search = user;
    for (size_t i = 0; i < size / 8; i++)
        if (page[i] == search->want) {
            search->at[search->count] = at + i * 8;
            if (++search->count == MOST_REFS)
                return 1;
        }
    return 0;
}

static void objs_command(const char *text, char *out, size_t size) {
    static struct obj_search search;
    unsigned long long class;
    if (sscanf(text, "objs %llx", &class) != 1) {
        snprintf(out, size, "objs error");
        return;
    }
    search.want = g_slide + class, search.count = 0;
    each_page(objs_in_page, &search);
    pthread_mutex_lock(&g_lock);
    uintptr_t ctl = playback();
    pthread_mutex_unlock(&g_lock);
    size_t k = (size_t)snprintf(out, size, "objs ctl=0x%lx", (unsigned long)ctl);
    for (int i = 0; i < search.count && k < size; i++)
        k += (size_t)snprintf(out + k, size - k, " 0x%lx", (unsigned long)search.at[i]);
}

static void ints_command(const char *text, char *out, size_t size) {
    int lo, hi, step;
    char extra;
    if ((sscanf(text, "ints %d %d %c", &lo, &hi, &extra) == 2 || sscanf(text, "dbls %d %d %c", &lo, &hi, &extra) == 2) &&
        lo <= hi) {
        g_hit_doubles = text[0] == 'd';
        snprintf(out, size, "ints %ld", search_ints(lo, hi));
    }
    else if (sscanf(text, "ints %d %c", &step, &extra) == 1 && strchr("+-", text[5]))
        snprintf(out, size, "ints %ld", narrow_ints(step, step));
    else if (!strcmp(text, "ints more") || !strcmp(text, "ints less"))
        snprintf(out, size, "ints %ld", text[5] == 'm' ? narrow_ints(1, 3) : narrow_ints(-3, -1));
    else if (!strcmp(text, "ints list")) {
        size_t k = (size_t)snprintf(out, size, "ints");
        for (size_t i = 0; i < g_hit_count && i < 40 && k < size; i++)
            k += (size_t)snprintf(out + k, size - k, " 0x%lx=%g", (unsigned long)g_hits[i].at, g_hits[i].was);
    } else
        snprintf(out, size, "ints error");
}

// The arrangement playing: the controller has its own copy of its description (the class's object, in it), named as
// its .sng is (e.g. amonamarthwayofvikings_lead); "-" if it hasn't one there
#define ARRANGEMENT 0xa8                 // the controller's copy of it,
#define ARRANGEMENT_CLASS 0x1017f8c20    // of this class (its table, as the image has it),
#define ARRANGEMENT_NAME 0x18            // its name, a string
static void arrangement_name(uintptr_t ctl, char *out) {
    uint64_t class = 0;
    if (!ctl || !peek(ctl + ARRANGEMENT, &class, sizeof class) || class != g_slide + ARRANGEMENT_CLASS ||
        game_string(ctl + ARRANGEMENT + ARRANGEMENT_NAME, out) || !out[0] || strchr(out, ' '))
        strcpy(out, "-");
}

// The time command's answer: the song's time (exactly: its controller's), the screen (paused, or playing), and the
// arrangement playing
static void time_command(char *out, size_t size) {
    char arr[KEY_MOST];
    pthread_mutex_lock(&g_lock);
    uintptr_t ctl = playback();
    char t[32] = "-";
    if (ctl)
        snprintf(t, sizeof t, "%.4f", *(float *)(ctl + SONG_TIME));
    arrangement_name(ctl, arr);
    snprintf(out, size, "time t=%s screen=%s arr=%s", t, g_screen[0] ? g_screen : "-", arr);
    pthread_mutex_unlock(&g_lock);
}

// The notes command's answer: the note counts' changes from the one numbered from (each its number, its run, the
// song's time, and the counts then), NOTES_SAID at most, with the run they're of now (0: none found yet), the next change's number
// (ask from it next), the counts (-1: none read) and the arrangement playing
static void notes_command(const char *text, char *out, size_t size) {
    unsigned from;
    char extra, arr[KEY_MOST];
    if (sscanf(text, "notes %u %c", &from, &extra) != 1) {
        snprintf(out, size, "notes error");
        return;
    }
    pthread_mutex_lock(&g_lock);
    arrangement_name(playback(), arr);
    unsigned last = g_note_count, first = last > NOTES_KEPT && from < last - NOTES_KEPT ? last - NOTES_KEPT : from;
    if (first > last)
        first = last;
    if (last - first > NOTES_SAID)
        last = first + NOTES_SAID;
    int alive = g_stats != 0;
    size_t k = (size_t)snprintf(out, size, "notes run=%u next=%u hits=%d misses=%d streak=%d best=%d arr=%s", g_run,
                                last, alive ? g_counts[HITS] : -1, alive ? g_counts[MISSES] : -1,
                                alive ? g_counts[STREAK] : -1, alive ? g_counts[BEST_STREAK] : -1, arr);
    for (unsigned i = first; i < last && k < size; i++) {
        struct note_change *c = &g_notes[i % NOTES_KEPT];
        k += (size_t)snprintf(out + k, size - k, " %u:%u:%.3f:%d:%d", i, c->run, c->t, c->hits, c->misses);
    }
    pthread_mutex_unlock(&g_lock);
}

static void *listen_for_commands(void *arg) {
    int fd = (int)(intptr_t)arg;
    static char reply[2 * PEEK_MOST + 64];  // (this thread's)
    struct timeval wait = {0, 200000};  // (a look at whether it's stopping, this often)
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    while (!g_stopping) {
        char text[512];
        struct sockaddr_in from;
        socklen_t length = sizeof from;
        ssize_t n = recvfrom(fd, text, sizeof text - 1, 0, (struct sockaddr *)&from, &length);
        if (n < 0)
            continue;
        text[n] = 0;
        if (!strcmp(text, "time"))
            time_command(reply, sizeof reply);
        else if (!strcmp(text, "probe"))
            probe(reply, sizeof reply);
        else if (!strcmp(text, "ui"))
            ui_objects(reply, sizeof reply);
        else if (!strncmp(text, "peek ", 5))
            peek_command(text, reply, sizeof reply);
        else if (!strncmp(text, "songs", 5) || !strncmp(text, "focus ", 6))
            songs_command(text, reply, sizeof reply);
        else if (!strncmp(text, "ints ", 5) || !strncmp(text, "dbls ", 5))
            ints_command(text, reply, sizeof reply);
        else if (!strncmp(text, "refs ", 5))
            refs_command(text, reply, sizeof reply);
        else if (!strncmp(text, "objs ", 5))
            objs_command(text, reply, sizeof reply);
        else if (!strncmp(text, "notes ", 6))
            notes_command(text, reply, sizeof reply);
        else if (!strcmp(text, "kmixed"))
            kmixed_command(reply, sizeof reply);
        else if (command(text) < 0)
            snprintf(reply, sizeof reply, "riffloop error: not a command: %.100s", text);
        else
            state(reply, sizeof reply);
        sendto(fd, reply, strlen(reply), 0, (struct sockaddr *)&from, length);
    }
    return NULL;
}

// A hook point added: the loader's (loaded by it), else the runtime's by name (rc_hook_add_name), else by its address
// (rc_hook_add); 0, or -1
static const rearmed_loader_api *g_loader;

static int hook(const char *name, uint64_t vmaddr, pre_fn pre, post_fn post) {
    if (g_loader)
        return g_loader->hook(name, vmaddr, (rearmed_pre_fn)pre, (rearmed_post_fn)post, NULL);
    hook_add_name_fn by_name = (hook_add_name_fn)dlsym(RTLD_DEFAULT, "rc_hook_add_name");
    if (by_name)
        return by_name(name, pre, post, NULL);
    hook_add_fn by_address = (hook_add_fn)dlsym(RTLD_DEFAULT, "rc_hook_add");
    return by_address ? by_address(vmaddr, pre, post, NULL) : -1;
}

static pthread_t g_listener, g_looker;
static int g_fd = -1, g_threads;

// Started: by its constructor, loaded by the game; by the loader (rearmed_loader.h), loaded by it
static int start(void) {
    uint64_t *slide = dlsym(RTLD_DEFAULT, "rc_slide");
    if (!slide || (!g_loader && !dlsym(RTLD_DEFAULT, "rc_hook_add_name") && !dlsym(RTLD_DEFAULT, "rc_hook_add"))) {
        fprintf(stderr, LOG_PREFIX "not an RS Re-ARMed game with mods (1.2.0 or later): off\n");
        return -1;
    }
    g_slide = *slide;
    g_call_guest = (call_guest_fn)dlsym(RTLD_DEFAULT, "rc_call_guest");
    g_hooked = hook("rr_speed_ratio", RR_SPEED_RATIO, speed_pre, NULL) == 0 &&
               hook("game_frame", GAME_FRAME, frame_pre, NULL) == 0;
    if (!g_hooked)
        fprintf(stderr, LOG_PREFIX "this build hasn't the rr_speed_ratio and game_frame hook points: off\n");
    else if (hook("input_sink", INPUT_SINK, wheel_pre, NULL) != 0)
        fprintf(stderr, LOG_PREFIX "no input_sink hook point: the song list's wheel as the game has it\n");
    if (g_hooked && hook("frontend_open_file", FRONTEND_OPEN_FILE, open_pre, NULL) != 0)
        fprintf(stderr, LOG_PREFIX "no frontend_open_file hook point: the game's movies only\n");
    const char *port_text = getenv("RS_RIFFLOOP_PORT");
    int port = port_text ? atoi(port_text) : DEFAULT_PORT;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in at = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port),
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    int reuse = 1;
    if (fd >= 0)
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);  // (loaded again: at once)
    if (fd < 0 || bind(fd, (struct sockaddr *)&at, sizeof at) < 0) {
        fprintf(stderr, LOG_PREFIX "can't listen on 127.0.0.1:%d\n", port);
        if (fd >= 0)
            close(fd);
        return 0;  // (its hooks still on: the loop made, as asked by nothing)
    }
    g_fd = fd;
    g_threads = pthread_create(&g_listener, NULL, listen_for_commands, (void *)(intptr_t)fd) == 0;
    if (g_threads && g_hooked)
        g_threads += pthread_create(&g_looker, NULL, look_for_playback, NULL) == 0;
    fprintf(stderr, LOG_PREFIX "listening on 127.0.0.1:%d%s\n", port, g_hooked ? "" : " (but off: see above)");
    return 0;
}

__attribute__((constructor)) static void riffloop_load(void) {
    if (!dlsym(RTLD_DEFAULT, "rearmed_loader"))  // (with the loader there, it starts it)
        start();
}

__attribute__((visibility("default"))) int rearmed_mod_start(const rearmed_loader_api *loader) {
    g_loader = loader;
    return start();
}

// Stopped by the loader (its hooks off already): its threads ended, the song's phrases as they were
__attribute__((visibility("default"))) void rearmed_mod_stop(void) {
    g_stopping = 1;
    if (g_threads >= 1)
        pthread_join(g_listener, NULL);
    if (g_threads >= 2)
        pthread_join(g_looker, NULL);
    if (g_fd >= 0)
        close(g_fd);
    pthread_mutex_lock(&g_lock);
    put_back();
    pthread_mutex_unlock(&g_lock);
    take_list_press();
    free(g_hits);
    g_hits = NULL;
}
