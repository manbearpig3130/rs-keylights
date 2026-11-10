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
// rr_speed_ratio hook point); its table is changed on the game's thread (game_frame), so any RS Re-ARMed with mods
// (1.2.0 and later) will do.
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
#define INPUT_SINK 0x100ba1190  // (code: KEY_DOWN or KEY_UP, the macOS key code, its character): a key, as typed
#define KEY_DOWN 1
#define KEY_UP 2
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
enum { RBX = 3, RSP = 4, RSI = 6, RDI = 7 };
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
    for (int i = 0; i < count; i++) {
        float start = *phrase_time(first, i, PHRASE_START), end = *phrase_time(first, i, PHRASE_END);
        if (from < 0 && start <= g_a && g_a < end)
            from = i;
        if (start < g_b && g_b <= end)
            to = i;
    }
    if (from < 0 || to < from) {
        fprintf(stderr, LOG_PREFIX "%.3f-%.3f s isn't in the song's phrases\n", g_a, g_b);
        return;
    }
    if (from > 0)
        change(phrase_time(first, from - 1, PHRASE_END), g_a);
    change(phrase_time(first, from, PHRASE_START), g_a);
    change(phrase_time(first, to, PHRASE_END), g_b);
    if (to + 1 < count)
        change(phrase_time(first, to + 1, PHRASE_START), g_b);
    g_first = from, g_last = to, g_to_pick = 1;
    fprintf(stderr, LOG_PREFIX "%.3f-%.3f s: phrases %d-%d now (pick them in Riff Repeater)\n", g_a, g_b, from + 1,
            to + 1);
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

static int wheel_pre(void *c, void *user) {
    (void)user;
    guest_regs *g = c;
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

// Once a frame, on the game's thread: the game's screen seen (paused or resumed, if asked, on the screen for it); the
// song's table with the range as phrases of their own (made again as it moves, or another song plays), or as it was
static int frame_pre(void *c, void *user) {
    (void)c, (void)user;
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
    uintptr_t ctl = controller(), song = ctl ? *(uintptr_t *)(ctl + SONG) : 0, first;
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
        char text[256];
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
    free(g_hits);
    g_hits = NULL;
}
