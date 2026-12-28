// Stands in for the game for riffloop: it has the runtime's hook functions (by name; built with BY_ADDRESS, by
// address only, as the 1.3.0 release), loads the mod, and calls its hooks as the game would: Riff Repeater's speed
// asked for (the playback controller in rbx), and frames. Commands go to the mod over UDP, as rs-keylights sends
// them (on Linux over a unix datagram socket, RS_RIFFLOOP_SOCKET). Prints what it checks; exits 1 on a failure.
#ifdef __linux__
#define _GNU_SOURCE
#endif
#include <arpa/inet.h>
#include <dlfcn.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/un.h>
#endif

typedef int (*pre_fn)(void *c, void *user);
typedef void (*post_fn)(void *c, void *user);
typedef struct {
    uint64_t r[16];
} regs;

static struct {
    const char *name;
    pre_fn pre;
    post_fn post;
} g_hooks[8];
static int g_count, g_failed;
static const char *g_points[] = {"rr_loop_range", "game_frame", "rr_speed_ratio", "ak_src_submit", NULL};  // (this
// "build"'s)
static uint64_t g_addresses[] = {0x1004341a0, 0x10017a020, 0x1002ddd70, 0x100b0e6a0};  // (the same points' addresses)
uint64_t rc_slide;  // (the runtime's: the image's addresses to the host's; set so the image's globals are g_globals)
static uintptr_t g_globals[0x10000];  // the image's globals from 0x1018e0000: the game's (its data, +0x28, its
#define GAME_GLOBAL (g_globals[0x2410 / 8])  // settings, +0x20), the UI's (the screen it's on, +0x48, and the
#define UI_GLOBAL (g_globals[0xf7c8 / 8])    // menu taking UI events, +0x40), and whether Wwise has started (a bool)
#define WWISE_READY (*((unsigned char *)g_globals + 0x7eac8))
static unsigned char g_ui[0x50], g_screen[0x100], g_menu[0x10];
static int64_t g_list_moved;  // (the song list's move: how far up, and how often)
static int g_list_moves;
static int g_accepts = 1, g_pause_events, g_riff_events, g_keys[64], g_key_count;  // (the menu takes UI events; the pause events
// it was sent, and the keys typed: code, key code and character)
static unsigned char g_game_object[0x40], g_game_data[0x40], g_settings[0x40];
static uint64_t g_picked[2][3];  // what Riff Repeater's menu setters were called with: start, end
static int g_picks;
static float g_set_speed = -1.0f;  // and its settings' setters: speed, Accelerator, passes
static int g_set_accelerator = -1, g_set_passes = -1;
static unsigned char *g_mixer_menu;  // the mixer menu, open; its Music slider, where the menu's map has it, the
static unsigned char g_slider[0x100];  // value it was last given, and how often it was shown
static uintptr_t g_slider_at;
static float g_slider_value = -1.0f, g_slider_handle = -1.0f;  // (its number; where its handle was put)
static int g_slider_shows, g_slider_in_map = 1;
static const char *g_slider_key;
static unsigned char *g_slider_watched;  // (another slider: Riff Repeater's Speed)
static float g_music = 80.0f;  // the mixer's Music volume, the profile's option; how often it was set, and asked
static int g_music_sets, g_music_asks;  // for
static float g_guitar = 70.0f, g_bass = 90.0f;  // and its Guitar and Bass volumes

static int g_guest_calls;  // (the game's functions called, any)

uint64_t rc_call_guest(uint64_t fn, const uint64_t *ints, int nint, const uint64_t *dbls, int ndbl, uint64_t *xmm0) {
    g_guest_calls++;
    int which = fn - rc_slide == 0x1002b93d0 ? 0 : fn - rc_slide == 0x1002b94d0 ? 1 : -1;
    if (which >= 0 && nint == 3) {
        memcpy(g_picked[which], ints, sizeof g_picked[which]);
        g_picks++;
    }
    if (fn - rc_slide == 0x1002b8a40 && nint == 2 && ndbl == 1)
        memcpy(&g_set_speed, &dbls[0], sizeof g_set_speed);
    if (fn - rc_slide == 0x1002b8c30 && nint == 2 && ints[0] == (uintptr_t)g_settings && g_set_speed > 0.0f)
        memcpy(xmm0, &g_set_speed, sizeof g_set_speed);  // (its speed, as the game has it)
    if (fn - rc_slide == 0x1002b8900 && ints[0] == (uintptr_t)g_settings) {  // (its Accelerator, as the game has it:
        // written where it's told to, as the game's does; without that, this stand-in stops as the game would)
        if (nint != 3 || !ints[2])
            abort();
        *(unsigned char *)(uintptr_t)ints[2] = g_set_accelerator > 0;
        return 0xab01;  // (it has it: only al counts)
    }
    if (fn - rc_slide == 0x1002b8990 && nint == 3)
        g_set_accelerator = (int)ints[2];
    if (fn - rc_slide == 0x1002b8f30 && nint == 3)
        g_set_passes = (int)ints[2];
    if (fn - rc_slide == 0x1003151a0 && nint >= 1 && ints[0] == (uintptr_t)g_menu)
        return 0xdead00 | (uint64_t)g_accepts;  // (only al counts)
    if (fn - rc_slide == 0x100314f70 && nint == 3 && ints[0] == (uintptr_t)g_menu && ints[1] == 0x98 && ints[2] == 0)
        g_pause_events++;
    if (fn - rc_slide == 0x100314f70 && nint == 3 && ints[0] == (uintptr_t)g_menu && ints[1] == 0x87 && ints[2] == 0)
        g_riff_events++;
    if (fn - rc_slide == 0x1002ee890 && nint == 2)
        g_list_moved = (int64_t)ints[1], g_list_moves++;
    if ((fn - rc_slide == 0x1002e6380 || fn - rc_slide == 0x1002e5df0) && nint == 2 && g_mixer_menu &&
        ints[0] == (uintptr_t)g_mixer_menu + 0x88) {  // (its map of sliders: found, and where its pointer is)
        g_slider_key = *(const char **)(uintptr_t)ints[1];
        if (fn - rc_slide == 0x1002e6380)
            return g_slider_in_map ? 0x51de : ints[0];
        return (uintptr_t)&g_slider_at;
    }
    if (fn - rc_slide == 0x100521ab0 && nint == 2 && ndbl == 1 && ints[1] == 1 &&
        (ints[0] == (uintptr_t)g_slider || ints[0] == (uintptr_t)g_slider_watched)) {
        memcpy(&g_slider_value, &dbls[0], sizeof g_slider_value);  // (its number, and its value)
        memcpy((unsigned char *)(uintptr_t)ints[0] + 0xb8, &dbls[0], sizeof g_slider_value);
    }
    if (fn - rc_slide == 0x100521ca0 && nint == 1 && (ints[0] == (uintptr_t)g_slider || ints[0] == (uintptr_t)g_slider_watched))
        g_slider_shows++, g_slider_handle = *(float *)((unsigned char *)(uintptr_t)ints[0] + 0xb8);
    if (fn - rc_slide == 0x1001c1bd0 && nint == 2 && ndbl == 1 && ints[0] == 0 &&
        !strcmp((const char *)(uintptr_t)ints[1], "MusicVolume")) {  // (the profile's option set)
        memcpy(&g_music, &dbls[0], sizeof g_music);
        g_music_sets++;
    }
    if ((fn - rc_slide == 0x1001c1bd0 || fn - rc_slide == 0x1001c1540) && nint >= 2 && ints[0] == 0) {
        const char *option = (const char *)(uintptr_t)ints[1];
        float *level = !strcmp(option, "GuitarVolume") ? &g_guitar : !strcmp(option, "BassVolume") ? &g_bass : NULL;
        if (level && ndbl == 1)
            memcpy(level, &dbls[0], sizeof *level);
        else if (level && nint == 3) {
            *(float *)(uintptr_t)ints[2] = *level;
            return 1;
        }
    }
    if (fn - rc_slide == 0x1001c1540 && nint == 3 && ints[0] == 0 && !strcmp((const char *)(uintptr_t)ints[1], "MusicVolume")) {
        *(float *)(uintptr_t)ints[2] = g_music;
        g_music_asks++;
        return 0xbeef01;  // (true: only al counts)
    }
    if (fn - rc_slide == 0x100ba1190 && nint == 3 && g_key_count < 20) {
        g_keys[3 * g_key_count] = (int)ints[0], g_keys[3 * g_key_count + 1] = (int)ints[1];
        g_keys[3 * g_key_count + 2] = (int)ints[2];
        g_key_count++;
    }
    return 0;
}

static int add(const char *name, pre_fn pre, post_fn post) {
    for (const char **p = g_points; *p; p++)
        if (!strcmp(*p, name) && g_count < 8) {
            g_hooks[g_count].name = *p, g_hooks[g_count].pre = pre, g_hooks[g_count].post = post;
            g_count++;
            return 0;
        }
    return -1;
}

#ifndef BY_ADDRESS  // (a build with names)
int rc_hook_add_name(const char *name, pre_fn pre, post_fn post, void *user) {
    (void)user;
    return add(name, pre, post);
}
#endif

int rc_hook_add(uint64_t vmaddr, pre_fn pre, post_fn post, void *user) {  // (the 1.3.0 release: by address only)
    (void)user;
    for (int i = 0; g_points[i]; i++)
        if (g_addresses[i] == vmaddr)
            return add(g_points[i], pre, post);
    return -1;
}

static void check(int ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "FAILED", what);
    g_failed |= !ok;
}

static int hook(const char *name) {
    for (int i = 0; i < g_count; i++)
        if (!strcmp(g_hooks[i].name, name))
            return i;
    return -1;
}

// Riff Repeater's speed asked for, from where (a return address, as the image has it), the controller in rbx
static void speed(uint64_t back, unsigned char *ctl) {
    uint64_t stack[2] = {back + rc_slide, 0};
    regs c = {0};
    c.r[4] = (uintptr_t)stack, c.r[3] = (uintptr_t)ctl;
    g_hooks[hook("rr_speed_ratio")].pre(&c, NULL);
}

static void frame(void) {
    regs c = {0};
    g_hooks[hook("game_frame")].pre(&c, NULL);
}

#ifndef BY_ADDRESS
// RS Re-ARMed's MOD SETTINGS (rc_settings.h, 1.25.0): kept, and changed as its arrow keys do. Not in the older build
typedef struct {
    uint32_t size;
    const char *page, *id, *label, *help;
    const char *const *choices;
    int32_t value;
    void (*changed)(int value, void *user);
    void *user;
} setting;
static struct { setting s; char id[32]; int n; } g_setting[32];
static int g_setting_n;
int rc_setting_add(const setting *s) {
    g_setting[g_setting_n].s = *s;
    snprintf(g_setting[g_setting_n].id, sizeof g_setting[0].id, "%s", s->id);
    while (s->choices[g_setting[g_setting_n].n])
        g_setting[g_setting_n].n++;
    return g_setting[g_setting_n].n < 2 || g_setting[g_setting_n].n > 16 ? -1 : g_setting_n++;
}
int rc_setting_set(int h, int value) {
    return h < 0 || h >= g_setting_n || value < 0 || value >= g_setting[h].n ? -1 : (g_setting[h].s.value = value, 0);
}
static int called(const char *id) {
    int h = 0;
    while (h < g_setting_n - 1 && strcmp(g_setting[h].id, id))
        h++;
    return h;
}
static int is(const char *id, const char *text) {
    int h = called(id);
    return !strcmp(g_setting[h].s.choices[g_setting[h].s.value], text);
}
static void press(const char *id, int by) {
    int h = called(id);
    g_setting[h].s.value = (g_setting[h].s.value + by + g_setting[h].n) % g_setting[h].n;
    g_setting[h].s.changed(g_setting[h].s.value, g_setting[h].s.user);
}
static void frames(int n) {
    while (n--)
        frame();
}
#endif

// A Wwise source's decoded block handed on (ak_src_submit): the source, the samples (in place), frames, rate, mask
static void submit(unsigned char *src, int16_t *pcm, uint32_t frames, uint32_t rate, uint32_t mask) {
    regs c = {0};
    c.r[7] = (uintptr_t)src, c.r[6] = (uintptr_t)pcm, c.r[2] = frames, c.r[1] = rate, c.r[8] = mask;
    g_hooks[hook("ak_src_submit")].pre(&c, NULL);
}

static int all_are(const int16_t *pcm, int frames, int16_t left, int16_t right) {
    for (int f = 0; f < frames; f++)
        if (pcm[2 * f] != left || pcm[2 * f + 1] != right)
            return 0;
    return 1;
}

// The game on a screen: its name inside the screen (short), or pointed to
static void on_screen(const char *name) {
    static char outside[64];
    memset(g_screen, 0, sizeof g_screen);
    if (strlen(name) < 16) {
        strcpy((char *)g_screen + 0xe0, name);
        *(uintptr_t *)(g_screen + 0xf8) = (uintptr_t)(g_screen + 0xf0);
    } else {
        strcpy(outside, name);
        *(uintptr_t *)(g_screen + 0xe0) = (uintptr_t)outside;
        *(uintptr_t *)(g_screen + 0xf8) = (uintptr_t)outside + strlen(outside);
    }
}

#ifdef __linux__
// A client of the mod's socket, as rs-keylights' is: bound to a name of its own (autobound), connected to the path
static int client(void) {
    int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    struct sockaddr_un to = {.sun_family = AF_UNIX}, me = {.sun_family = AF_UNIX};
    snprintf(to.sun_path, sizeof to.sun_path, "%s", getenv("RS_RIFFLOOP_SOCKET"));
    bind(fd, (struct sockaddr *)&me, sizeof(sa_family_t));
    connect(fd, (struct sockaddr *)&to, sizeof to);
    return fd;
}
#endif

static void send_command(const char *text, char *reply, size_t size) {
#ifdef __linux__
    int fd = client();
    struct timeval wait = {2, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    send(fd, text, strlen(text), 0);
#else
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(atoi(getenv("RS_RIFFLOOP_PORT"))),
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    struct timeval wait = {2, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    sendto(fd, text, strlen(text), 0, (struct sockaddr *)&to, sizeof to);
#endif
    ssize_t n = recv(fd, reply, size - 1, 0);
    reply[n > 0 ? n : 0] = 0;
    close(fd);
}

// A song: its phrases (iterations), as played: 8 s each from 8 s on
#define PHRASES 12
typedef struct {
    unsigned char song[0x200], phrases[PHRASES * 0x58];
} song_t;

static void song_make(song_t *s, uint64_t class) {
    memset(s, 0, sizeof *s);
    *(uint64_t *)s->song = class;
    *(uintptr_t *)(s->song + 0x1c0) = (uintptr_t)s->phrases;
    *(uintptr_t *)(s->song + 0x1c8) = (uintptr_t)(s->phrases + sizeof s->phrases);
    for (int i = 0; i < PHRASES; i++)
        *(float *)(s->phrases + i * 0x58 + 0x24) = 8.0f + 8 * i, *(float *)(s->phrases + i * 0x58 + 0x28) = 16.0f + 8 * i;
}

static float start_of(song_t *s, int i) {
    return *(float *)(s->phrases + i * 0x58 + 0x24);
}

static float end_of(song_t *s, int i) {
    return *(float *)(s->phrases + i * 0x58 + 0x28);
}

static int as_it_was(song_t *s) {
    for (int i = 0; i < PHRASES; i++)
        if (start_of(s, i) != 8.0f + 8 * i || end_of(s, i) != 16.0f + 8 * i)
            return 0;
    return 1;
}

int main(int argc, char **argv) {
    GAME_GLOBAL = (uintptr_t)g_game_object;
    rc_slide = (uintptr_t)g_globals - 0x1018e0000;  // (before it's loaded: it reads it as it starts)
    *(uintptr_t *)(g_game_object + 0x28) = (uintptr_t)g_game_data;
    *(uintptr_t *)(g_game_data + 0x20) = (uintptr_t)g_settings;
#ifdef __linux__
    const char *sock_path = getenv("RS_RIFFLOOP_SOCKET");
    struct stat st;
    ino_t stale_ino = 0;
    if (sock_path) {  // (a socket left there by a run before, nothing listening on it: replaced)
        int stale = socket(AF_UNIX, SOCK_DGRAM, 0);
        struct sockaddr_un at = {.sun_family = AF_UNIX};
        snprintf(at.sun_path, sizeof at.sun_path, "%s", sock_path);
        unlink(sock_path);
        bind(stale, (struct sockaddr *)&at, sizeof at);
        close(stale);
        stale_ino = lstat(sock_path, &st) == 0 ? st.st_ino : 0;
    }
#endif
    void *mod;
    if (argc != 2 || !(mod = dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL))) {
        fprintf(stderr, "usage: host MOD (%s)\n", dlerror());
        return 2;
    }
    (void)mod;  // (on Linux, its stop and start called: below)
    char reply[4096];
    static unsigned char ctl[0x600];
    static song_t song, other;
    song_make(&song, 0x50e6);
    song_make(&other, 0x50e6);
    *(uint64_t *)ctl = 0xc1a55;  // (its class)
    *(int32_t *)(ctl + 0xc) = 0;  // (its player)
    *(float *)(ctl + 0x4dc) = 50.0f;
    *(uintptr_t *)(ctl + 0x90) = (uintptr_t)song.song;

    check(hook("rr_speed_ratio") >= 0 && hook("game_frame") >= 0, "it hooks Riff Repeater's speed and the frames");
    send_command("status", reply, sizeof reply);
    check(!strcmp(reply, "riffloop hook=1 riff=0 loop=- ctl=0 phrases=- speed=-1 accel=-1 passes=-1 screen=- keys=0 music=- guitar=-,- parts=0:0"), reply);
    send_command("time", reply, sizeof reply);
    check(!strcmp(reply, "time t=- screen=- arr=-"), reply);
    send_command("status", reply, sizeof reply);  // (asked for: its speed and music read on the next frame)
    send_command("speed 70", reply, sizeof reply);
    frame();
    frame();
    check(g_guest_calls == 0, "no screen yet (the game starting): none of its functions called (it crashed so)");
    *(uintptr_t *)(g_ui + 0x48) = (uintptr_t)g_screen, *(uintptr_t *)(g_ui + 0x40) = (uintptr_t)g_menu;
    UI_GLOBAL = (uintptr_t)g_ui;
    on_screen("LearnASong_Game");  // (a song's screen: the game's functions called from now on)
    frame();
    check(g_set_speed == 70.0f, "asked for before then: done once it shows one");
    speed(0x1002b0000, ctl);  // (from elsewhere: not it)
    send_command("loop 42.5 75.5", reply, sizeof reply);
    frame();
    check(as_it_was(&song), "no song seen yet: nothing changed");
    speed(0x1004368bb, ctl);  // (the controller in rbx)
    frame();
    check(start_of(&song, 4) == 42.5f && end_of(&song, 3) == 42.5f && end_of(&song, 8) == 75.5f &&
          start_of(&song, 9) == 75.5f, "the range as phrases of their own: 5 to 9, their neighbours meeting them");
    check(start_of(&song, 5) == 48.0f && end_of(&song, 4) == 48.0f, "the phrases inside it as they were");
    check(g_picks == 2 && g_picked[0][0] == (uintptr_t)g_settings && g_picked[0][1] == 0 && g_picked[0][2] == 4 &&
          g_picked[1][2] == 8, "and picked for Riff Repeater (its menu's setters: phrases 4 and 8, from 0)");
    frame();
    check(g_picks == 2, "picked once, as it's made");
    send_command("status", reply, sizeof reply);
    check(!strcmp(reply, "riffloop hook=1 riff=1 loop=42.500,75.500 ctl=1 t=50.000 from=riff phrases=5-9 speed=70 accel=0 "
                         "passes=-1 screen=LearnASong_Game keys=0 music=- guitar=-,- parts=0:0"), reply);
    send_command("time", reply, sizeof reply);
    check(!strcmp(reply, "time t=50.0000 screen=LearnASong_Game arr=-"), reply);  // (just the time: following it closely)

    // Riff Repeater's menu open: its Speed slider found by its class and name, and moved with the speed
    static unsigned char *volatile speed_kept;
    unsigned char *speed_slider = speed_kept = calloc(1, 0x100);
    *(uint64_t *)speed_slider = rc_slide + 0x101803f70;
    strcpy((char *)speed_slider + 0x28, "Speed");
    *(uintptr_t *)(speed_slider + 0x38) = (uintptr_t)speed_slider + 0x28 + 5;
    *(uintptr_t *)(speed_slider + 0x40) = (uintptr_t)speed_slider + 0x38;
    *(float *)(speed_slider + 0xc8) = 1.0f, *(float *)(speed_slider + 0xcc) = 100.0f;
    g_slider_watched = speed_slider;
    *(uintptr_t *)(g_ui + 0x48) = (uintptr_t)g_screen, *(uintptr_t *)(g_ui + 0x40) = (uintptr_t)g_menu;
    UI_GLOBAL = (uintptr_t)g_ui;
    on_screen("LearnASong_RiffRepeater");
    frame();
    send_command("speed 70", reply, sizeof reply);
    send_command("accel on", reply, sizeof reply);
    send_command("passes 2", reply, sizeof reply);
    check(strstr(reply, "speed=70 accel=1 passes=2") != NULL, reply);
    frame();
    check(g_set_speed == 70.0f && g_set_accelerator == 1 && g_set_passes == 2,
          "Riff Repeater's speed, Accelerator and passes set, on the game's thread");
    check(g_slider_value == 70.0f && g_slider_shows == 1, "its menu's Speed slider moved with it");
    send_command("speed 150", reply, sizeof reply);
    frame();
    check(g_set_speed == 150.0f && g_slider_value == 150.0f && g_slider_handle == 100.0f &&
          *(float *)(speed_slider + 0xb8) == 150.0f, "past 100%: the speed set, its number too, its handle at its end");
    strcpy((char *)speed_slider + 0x28, "Mastr");  // (another slider of its menu)
    send_command("speed 80", reply, sizeof reply);
    frame();
    check(g_set_speed == 80.0f && g_slider_value == 150.0f, "not its Speed slider: left alone");
    g_set_speed = 55.0f;  // (the game's own slider moved it)
    send_command("status", reply, sizeof reply);
    frame();
    send_command("status", reply, sizeof reply);
    check(strstr(reply, " speed=55 ") != NULL, reply);
    send_command("speed 70", reply, sizeof reply);
    frame();
    g_slider_watched = NULL, g_slider_shows = 0, g_slider_value = -1.0f;
    UI_GLOBAL = 0;  // (no UI yet, as the tests after it have it)
    frame();
    send_command("speed 500", reply, sizeof reply);
    check(!strncmp(reply, "riffloop error", 14), "no speed past 200%");

    send_command("loop 41 46", reply, sizeof reply);  // (inside one phrase)
    frame();
    check(start_of(&song, 4) == 41.0f && end_of(&song, 4) == 46.0f && end_of(&song, 3) == 41.0f &&
          start_of(&song, 5) == 46.0f, "a range in one phrase: that phrase, just it");
    check(end_of(&song, 8) == 80.0f && start_of(&song, 9) == 80.0f, "the phrases it was before as they were");
    send_command("status", reply, sizeof reply);
    check(strstr(reply, "phrases=5-5") != NULL, reply);

    send_command("off", reply, sizeof reply);
    frame();
    check(as_it_was(&song), "off: the song's phrases as they were");

    send_command("loop 2 5", reply, sizeof reply);  // (before its first phrase)
    frame();
    check(as_it_was(&song), "outside its phrases: nothing changed");
    send_command("status", reply, sizeof reply);
    check(strstr(reply, "riff=0") != NULL, reply);
    send_command("loop 2 20", reply, sizeof reply);  // (from before its first phrase, as one set at its very start)
    frame();
    check(start_of(&song, 0) == 8.0f && end_of(&song, 1) == 20.0f && start_of(&song, 2) == 20.0f,
          "starting before its first phrase: from that one's start");
    send_command("status", reply, sizeof reply);
    check(strstr(reply, "riff=1") != NULL && strstr(reply, "phrases=1-2") != NULL, reply);
    send_command("off", reply, sizeof reply);
    frame();
    check(as_it_was(&song), "and put back");

    send_command("loop 20 30", reply, sizeof reply);
    frame();
    check(start_of(&song, 1) == 20.0f && end_of(&song, 2) == 30.0f, "made");
    *(uintptr_t *)(ctl + 0x90) = (uintptr_t)other.song;  // another song playing
    frame();
    check(as_it_was(&song) && start_of(&other, 1) == 20.0f && end_of(&other, 2) == 30.0f,
          "another song: the first as it was, the range in the other");
    *(uintptr_t *)(ctl + 0x90) = (uintptr_t)song.song;
    *(uint64_t *)other.song = 0xf7ee;  // (and the other one let go: something else now)
    frame();
    check(start_of(&other, 1) == 20.0f, "not written to once it's something else");
    *(uint64_t *)ctl = 0xf7ee;  // (the controller let go)
    send_command("loop 60 70", reply, sizeof reply);
    frame();
    send_command("status", reply, sizeof reply);
    check(strstr(reply, "ctl=0") != NULL, "a controller let go isn't read");

    // Paused and resumed: on a song's screen, its pause event; on its pause screen, Escape (pressed, let go)
    send_command("pause", reply, sizeof reply);
    frame();
    check(g_pause_events == 0, "no UI yet: not paused");
    *(uintptr_t *)(g_ui + 0x48) = (uintptr_t)g_screen, *(uintptr_t *)(g_ui + 0x40) = (uintptr_t)g_menu;
    UI_GLOBAL = (uintptr_t)g_ui;
    on_screen("LearnASong_Game");
    frame();
    send_command("status", reply, sizeof reply);
    check(strstr(reply, " screen=LearnASong_Game") != NULL, reply);
    send_command("resume", reply, sizeof reply);
    frame();
    check(g_key_count == 0, "resumed, playing: nothing typed");
    send_command("pause", reply, sizeof reply);
    frame();
    check(g_pause_events == 1, "paused: the pause event, to the menu taking UI events");
    frame();
    check(g_pause_events == 1, "once");
    on_screen("NonStopPlay_RiffRepeater_Pause");  // (a name too long to be inside the screen)
    frame();
    send_command("status", reply, sizeof reply);
    check(strstr(reply, " screen=NonStopPlay_RiffRepeater_Pause") != NULL, reply);
    send_command("pause", reply, sizeof reply);
    frame();
    check(g_pause_events == 2, "paused already: sent again all the same (as on losing focus: the game's to take)");
    send_command("resume", reply, sizeof reply);
    frame();
    check(g_key_count == 1 && g_keys[0] == 1 && g_keys[1] == 53 && g_keys[2] == 0x1b, "resumed: Escape pressed");
    frame();
    check(g_key_count == 2 && g_keys[3] == 2 && g_keys[4] == 53, "and let go the next frame");
    on_screen("LearnASong_Game");
    g_accepts = 0;
    send_command("pause", reply, sizeof reply);
    frame();
    check(g_pause_events == 2, "a menu not taking UI events: not sent it");
    on_screen("LearnASong_RiffRepeater");
    g_accepts = 1;
    send_command("pause", reply, sizeof reply);
    frame();
    check(g_pause_events == 3, "on any screen, sent to the menu taking UI events (as on losing focus)");

    // Riff Repeater opened: on a song's screen, its own key's event (no range: at once); elsewhere nothing
    send_command("off", reply, sizeof reply);
    on_screen("LearnASong_Game");
    send_command("riff", reply, sizeof reply);
    frame();
    check(g_riff_events == 1, "riff: Riff Repeater's event, to the song's screen");
    frame();
    check(g_riff_events == 1, "once");
    on_screen("LearnASong_Pause");
    send_command("riff", reply, sizeof reply);
    frame();
    check(g_riff_events == 1, "not on a song's screen: not sent");
    on_screen("LearnASong_Game");
    frame();
    check(g_riff_events == 1, "and not later either");
    send_command("loop 60 70", reply, sizeof reply);  // (no song seen: the range can't be made)
    send_command("riff", reply, sizeof reply);
    for (int i = 0; i < 30; i++)
        frame();
    check(g_riff_events == 1, "a range not made yet: waited for it");
    frame();
    check(g_riff_events == 2, "then opened all the same");
    send_command("off", reply, sizeof reply);
    frame();

    // RS-Keylights' TONE MIXER: its rows taken (an error for what isn't one), nothing moved in the game yet
    send_command("kmix a0,63.5,1,Lead;keys,80,0,Launchkey keys", reply, sizeof reply);
    check(!strncmp(reply, "riffloop hook=", 14), reply);
    send_command("kmix a0,63.5,0,Lead,2,lead;drums,90,0,Drums,1,drums;music,80,0,Music,-1,music;all,63.5,1,All,-1,all",
                 reply, sizeof reply);
    check(!strncmp(reply, "riffloop hook=", 14), "kmix with lit keys and kinds (the new mixer's): taken");
    send_command("kmix a0,63.5,0,LEAD,1,lead,0;a1,64,0,RHYTHM,0,rhythm,1;a2,64,0,BASS,0,bass,2;drums,70,0,DRUMS,1,drums,3;"
                 "keys,80,0,KEYS,1,keys,6;all,80,0,ALL,-1,all,7;pdrums,100,0,DRUMS,-1,stem:drums,8;"
                 "pbass,100,0,BASS,-1,stem:bass,9;pguitar,100,0,GUITAR,-1,stem:guitar,10;"
                 "pvocals,100,0,VOCALS,-1,stem:vocals,11;ppiano,100,0,KEYS,-1,stem:keys,12;"
                 "pother,100,0,OTHER,-1,stem:other,13;music,80,0,MUSIC,-1,music,14;smaster,100,0,MASTER,-1,all,15",
                 reply, sizeof reply);
    check(!strncmp(reply, "riffloop hook=", 14), "kmix with both pages' columns, a split song's parts too: taken");
    send_command("kmix a0,63.5,Lead", reply, sizeof reply);
    check(!strncmp(reply, "riffloop hook=", 14), "kmix without its mute (an rs-keylights from before them): taken");
    send_command("kmix a0", reply, sizeof reply);
    check(strstr(reply, "riffloop error") != NULL, "kmix without a value and label: an error");
    send_command("kmixed", reply, sizeof reply);
    check(!strcmp(reply, "kmixed"), reply);
    send_command("ktones a0,LEAD,079 OVERDRIVE GT;keys,LAUNCHKEY KEYS,001 GRAND PIANO", reply, sizeof reply);
    check(!strncmp(reply, "riffloop hook=", 14), "ktones: taken");
    send_command("ktones a0,LEAD", reply, sizeof reply);
    check(strstr(reply, "riffloop error") != NULL, "ktones without a value: an error");

#ifndef BY_ADDRESS
    // The parts on MOD SETTINGS: a row each, in step with kmix; a change there waits for kmixed
    check(g_setting_n == 9, "MOD SETTINGS: whether there are stems, and eight parts' levels");
    send_command("kmix pdrums,84,0,DRUMS,-1,stem:drums,8;plead,20,1,LEAD,-1,stem:lead,10;gbass,0,0,BASS,-1,stem:bass:off,9",
                 reply, sizeof reply);
    frames(6);
    check(is("stems", "IN THIS SONG") && is("stem_drums", "80") && is("stem_lead", "MUTED"), "its rows as rs-keylights' are");
    check(is("stem_bass", "-") && is("stem_vocals", "-"), "a part not in the song, or off: \"-\"");
    press("stem_drums", 1);
    send_command("status", reply, sizeof reply);
    check(strstr(reply, " did=1") != NULL, "a level changed: the state says something was done");
    frames(12);
    check(is("stem_drums", "90"), "kept there while rs-keylights' row is behind");
    press("stem_lead", 1), press("stem_vocals", 1), press("stems", 1);
    check(is("stem_vocals", "-") && is("stems", "IN THIS SONG"), "a part not there, and the first row: put back");
    send_command("kmixed", reply, sizeof reply);
    check(!strcmp(reply, "kmixed pdrums=90 plead=mute"), reply);
    send_command("status", reply, sizeof reply);
    check(!strstr(reply, "did="), "asked for: nothing waits");
    send_command("kmix pdrums,100,0,DRUMS,-1,stem:drums,8;plead,0,0,LEAD,-1,stem:lead,10", reply, sizeof reply);
    usleep(1100 * 1000);
    frames(6);
    press("stem_drums", 1), press("stem_lead", -1);
    check(is("stem_drums", "100") && is("stem_lead", "0"), "up from 100 and down from 0: they stay, not round to the other end");
    send_command("kmixed", reply, sizeof reply);
    send_command("kmix keys,80,0,KEYS,1,keys,6", reply, sizeof reply);
    frames(6);
    check(is("stems", "NONE FOR THIS SONG") && is("stem_drums", "-"), "a song with none: said, no levels");
    usleep(3100 * 1000);
    frames(6);
    check(is("stems", "RS-KEYLIGHTS ISN'T FOLLOWING"), "rs-keylights silent for 3 s: said");
#endif

    // Keys typed, as on the keyboard: one at a time, pressed a frame then let go
    g_key_count = 0;
    send_command("key down", reply, sizeof reply);
    send_command("key down", reply, sizeof reply);
    send_command("key enter", reply, sizeof reply);
    check(strstr(reply, "riffloop hook=1") == reply && strstr(reply, " keys=3"), reply);
    for (int i = 0; i < 6; i++)
        frame();
    check(g_key_count == 6 && g_keys[0] == 1 && g_keys[1] == 125 && g_keys[2] == 0xf701 && g_keys[3] == 2 &&
          g_keys[4] == 125 && g_keys[6] == 1 && g_keys[7] == 125 && g_keys[9] == 2 && g_keys[12] == 1 &&
          g_keys[13] == 36 && g_keys[14] == 0x0d && g_keys[15] == 2, "down, down, enter: each pressed and let go");
    frame();
    check(g_key_count == 6, "and nothing more");
    send_command("key space", reply, sizeof reply);
    check(!strncmp(reply, "riffloop error", 14), "a key it hasn't isn't typed");
    send_command("key pagedown", reply, sizeof reply);
    frame();
    check(g_key_count == 7 && g_keys[18] == 1 && g_keys[19] == 121 && g_keys[20] == 0xf72d, "page down");
    frame();
    for (int i = 0; i < 65; i++)
        send_command("key up", reply, sizeof reply);
    check(!strncmp(reply, "riffloop error", 14), "nor more than 64 waiting");
    for (int i = 0; i < 140; i++)
        frame();

    send_command("loop 20 10", reply, sizeof reply);
    check(!strncmp(reply, "riffloop error", 14), "an end before the start is refused");
    send_command("probe", reply, sizeof reply);
    check(!strcmp(reply, "probe ctl=0"), reply);  // (the controller let go, above)
    *(uint64_t *)ctl = 0xc1a55;
    speed(0x1004368bb, ctl);
    send_command("probe", reply, sizeof reply);
    check(!strncmp(reply, "probe ctl=1 0x400=0 ", 20) && strstr(reply, " 0x4dc=50 ") && strstr(reply, " 0x6fc=0"),
          "probe: the controller's floats");

    // Outside Riff Repeater: the song's playback found by its class in memory, while a song's screen shows
    static unsigned char *volatile kept;  // (its address kept: else it's optimised away, nothing here reading it)
    unsigned char *played = kept = calloc(1, 0x600);  // (on the heap, as the game's are)
    static song_t its;
    song_make(&its, 0x50e6);
    *(uint64_t *)ctl = 0xf7ee;  // (Riff Repeater's let go)
    *(uint64_t *)played = rc_slide + 0x101800980;
    *(uintptr_t *)(played + 0x90) = (uintptr_t)its.song;
    *(float *)(played + 0x4dc) = 33.0f;
    on_screen("LearnASong_Game");
    frame();
    reply[0] = 0;
    for (int i = 0; i < 50 && !strstr(reply, "t=33.000"); i++) {
        usleep(100000);
        send_command("status", reply, sizeof reply);
    }
    check(strstr(reply, "ctl=1 t=33.000 from=scan") != NULL, reply);
    *(float *)(played + 0x4dc) = 34.5f;  // (stepped through, paused)
    send_command("status", reply, sizeof reply);
    check(strstr(reply, "t=34.500 from=scan") != NULL, "its time as it goes");
    // A range with only that one (Riff Repeater not open yet in this song): made and picked all the same, so its
    // menu opens on it the first time too
    send_command("loop 41 46", reply, sizeof reply);
    frame();
    send_command("status", reply, sizeof reply);
    check(strstr(reply, "riff=1") != NULL && strstr(reply, "from=scan") != NULL, reply);
    send_command("off", reply, sizeof reply);
    frame();
    // The player's note counts: the game's note statistics found by their class (and mark), each frame's changes
    // kept with the song's time
    send_command("notes 0", reply, sizeof reply);
    check(!strcmp(reply, "notes run=0 next=0 hits=-1 misses=-1 streak=-1 best=-1 arr=-"), reply);
    static unsigned char *volatile stats_kept;
    unsigned char *stats = stats_kept = calloc(1, 0x100);
    *(uint64_t *)stats = rc_slide + 0x1017f92c0;
    *(int32_t *)(stats + 0xc) = 111000;
    for (int i = 0; i < 50 && !strstr(reply, "run=1"); i++) {
        usleep(100000);
        send_command("notes 0", reply, sizeof reply);
    }
    frame();
    *(float *)(played + 0x4dc) = 35.25f;
    *(int32_t *)(stats + 0x40) = 1, *(int32_t *)(stats + 0x44) = 1, *(int32_t *)(stats + 0x4c) = 1;
    frame();
    frame();  // (no change: nothing kept)
    *(float *)(played + 0x4dc) = 35.5f;
    *(int32_t *)(stats + 0x50) = 1, *(int32_t *)(stats + 0x44) = 0;
    frame();
    send_command("notes 0", reply, sizeof reply);
    check(!strcmp(reply, "notes run=1 next=3 hits=1 misses=1 streak=0 best=1 arr=- 0:1:34.500:0:0 1:1:35.250:1:0 "
                         "2:1:35.500:1:1"), reply);
    send_command("notes 2", reply, sizeof reply);
    check(!strcmp(reply, "notes run=1 next=3 hits=1 misses=1 streak=0 best=1 arr=- 2:1:35.500:1:1"), reply);
    send_command("notes 9", reply, sizeof reply);
    check(!strcmp(reply, "notes run=1 next=3 hits=1 misses=1 streak=0 best=1 arr=-"), "asked from past the last: none");
    *(uint64_t *)stats = 0;  // (let go: the song left)
    frame();
    send_command("notes 3", reply, sizeof reply);
    check(!strncmp(reply, "notes run=1 next=3 hits=-1 misses=-1", 36), reply);
    *(uint64_t *)stats = rc_slide + 0x1017f92c0;  // (the song again: a new run, its counts from 0)
    memset(stats + 0x40, 0, 0x18);
    for (int i = 0; i < 50 && !strstr(reply, "run=2"); i++) {
        usleep(100000);
        send_command("notes 3", reply, sizeof reply);
    }
    frame();
    send_command("notes 3", reply, sizeof reply);
    check(!strcmp(reply, "notes run=2 next=4 hits=0 misses=0 streak=0 best=0 arr=- 3:2:35.500:0:0"), reply);
    send_command("notes", reply, sizeof reply);
    check(!strncmp(reply, "riffloop error", 14), "notes without where from: an error");

    *(uint64_t *)played = 0x1234;  // let go
    send_command("status", reply, sizeof reply);
    check(strstr(reply, "ctl=0") != NULL, "let go: not read");

    // To find things out: where the UI's objects are, and memory read safely
    char expected[128];
    send_command("ui", reply, sizeof reply);
    snprintf(expected, sizeof expected, "ui at=0x%lx screen=0x%lx menu=0x%lx", (unsigned long)g_ui,
             (unsigned long)g_screen, (unsigned long)g_menu);
    check(!strcmp(reply, expected), reply);
    snprintf(expected, sizeof expected, "peek %lx 4", (unsigned long)(g_screen + 0xe0));
    send_command(expected, reply, sizeof reply);
    check(!strcmp(reply, "peek 4c656172"), reply);  // ("Lear")
    send_command("peek 10 4", reply, sizeof reply);
    check(!strcmp(reply, "peek error"), "nothing there: an error, not a crash");

    // To find things out: whole numbers searched for, then narrowed as they change
    static int32_t *volatile index_kept;
    int32_t *index = index_kept = calloc(1, 4096);
    index[7] = 31;
    send_command("ints 25 40", reply, sizeof reply);
    check(!strncmp(reply, "ints ", 5) && atol(reply + 5) >= 1, reply);
    index[7] = 32;  // (down)
    send_command("ints +1", reply, sizeof reply);
    index[7] = 31;  // (up)
    send_command("ints -1", reply, sizeof reply);
    index[7] = 33;  // (down twice)
    send_command("ints more", reply, sizeof reply);
    check(!strcmp(reply, "ints 1"), reply);
    snprintf(expected, sizeof expected, "ints 0x%lx=33", (unsigned long)&index[7]);
    send_command("ints list", reply, sizeof reply);
    check(!strcmp(reply, expected), reply);

    static double *volatile focus_kept;
    double *focus = focus_kept = calloc(1, 4096);
    focus[3] = 57.0;
    send_command("dbls 50 70", reply, sizeof reply);
    check(!strncmp(reply, "ints ", 5) && atol(reply + 5) >= 1, reply);
    focus[3] = 58.0;
    send_command("ints more", reply, sizeof reply);
    focus[3] = 57.0;
    send_command("ints less", reply, sizeof reply);
    check(!strcmp(reply, "ints 1"), reply);
    snprintf(expected, sizeof expected, "ints 0x%lx=57", (unsigned long)&focus[3]);
    send_command("ints list", reply, sizeof reply);
    check(!strcmp(reply, expected), reply);

    // Learn a Song's song list: found by its class, the highlighted song read, and another highlighted
    static unsigned char *volatile list_kept;
    unsigned char *list = list_kept = calloc(1, 0x400), *rows = calloc(3, 0x20);
    const char *keys[] = {"3DooAway", "UpintheAir", "AVeryLongSongKeyName"};  // (the last one outside its string)
    for (int i = 0; i < 3; i++) {
        unsigned char *row = rows + i * 0x20;
        char *at = strlen(keys[i]) < 16 ? (char *)row : strdup(keys[i]);
        strcpy(at, keys[i]);
        if (at != (char *)row)
            *(uintptr_t *)row = (uintptr_t)at, *(uintptr_t *)(row + 0x18) = (uintptr_t)at + 32;
        else
            *(uintptr_t *)(row + 0x18) = (uintptr_t)row + 0x10;
        *(uintptr_t *)(row + 0x10) = (uintptr_t)at + strlen(keys[i]);
    }
    *(uint64_t *)list = rc_slide + 0x1017fcb40;
    *(uintptr_t *)(list + 0x320) = (uintptr_t)rows, *(uintptr_t *)(list + 0x328) = (uintptr_t)rows + 3 * 0x20;
    strcpy((char *)list + 0x2e8, "UpintheAir");
    *(uintptr_t *)(list + 0x2f8) = (uintptr_t)list + 0x2e8 + 10, *(uintptr_t *)(list + 0x300) = (uintptr_t)list + 0x2f8;
    send_command("songs", reply, sizeof reply);
    check(!strcmp(reply, "songs -"), "not on its screen: no list");
    on_screen("LearnASong_Songs");
    frame();
    send_command("songs", reply, sizeof reply);
    check(!strcmp(reply, "songs row=1 of=3 key=UpintheAir"), reply);
    send_command("songs list 0 10", reply, sizeof reply);
    check(!strcmp(reply, "songs of=3 3DooAway UpintheAir AVeryLongSongKeyName"), reply);
    send_command("focus AVeryLongSongKeyName", reply, sizeof reply);
    frame();
    check(g_list_moves == 1 && g_list_moved == -1, "focus: the list's own move, 1 down");
    send_command("focus 3DooAway", reply, sizeof reply);
    frame();
    check(g_list_moves == 2 && g_list_moved == 1, "and 1 up (from where it says it is)");
    send_command("focus NotASong", reply, sizeof reply);
    frame();
    check(g_list_moves == 2, "a key it hasn't: nothing");

    // The game's Music volume: asked for and set on the game's thread, once Wwise has started
    int asked = g_music_asks;
    send_command("music 50", reply, sizeof reply);
    frame();
    send_command("status", reply, sizeof reply);
    check(strstr(reply, " music=-") && g_music_sets == 0 && g_music_asks == asked, "Wwise not started: not asked, not set");
    WWISE_READY = 1;
    frame();
    send_command("status", reply, sizeof reply);
    check(strstr(reply, " music=80") != NULL, reply);  // (as the game has it)
    asked = g_music_asks;
    frame(), frame(), frame();
    check(g_music_asks <= asked + 1, "asked of Wwise once an answer, not every frame");
    send_command("music 62.5", reply, sizeof reply);
    check(strstr(reply, " music=62.5") != NULL, reply);  // (as it will be)
    check(g_music_sets == 0, "not set from the listener's thread");
    frame();
    check(g_music == 62.5f && g_music_sets == 1, "set as the game's mixer menu sets it: its profile's option");
    g_music = 40.0f;  // (the game's own mixer menu moved it)
    send_command("status", reply, sizeof reply);
    frame();
    send_command("status", reply, sizeof reply);
    check(strstr(reply, " music=40") != NULL, reply);
    check(strstr(reply, " guitar=70,90 ") != NULL, reply);  // (its Guitar and Bass volumes, as it has them)
    send_command("guitar 0 12.5", reply, sizeof reply);
    check(strstr(reply, " guitar=0,12.5 ") && g_guitar == 70.0f, "guitar: as it will be, not set from the listener's thread");
    frame();
    check(g_guitar == 0.0f && g_bass == 12.5f && g_music == 40.0f, "both set, the music left as it was");
    send_command("guitar 50", reply, sizeof reply);
    check(!strncmp(reply, "riffloop error", 14), "guitar: both levels, or neither");
    send_command("guitar 50 101", reply, sizeof reply);
    check(!strncmp(reply, "riffloop error", 14), "no bass volume past 100");
    // Its mixer menu open: found by its class, its Music slider (the second here) given the level and shown
    static unsigned char *volatile mixer_kept;
    static unsigned char names[2 * 0x20], slider_keys[2 * 0x20];
    static char key[] = "Buttons.musicVolume.States";
    strcpy((char *)names, "guitarVolume"), strcpy((char *)names + 0x20, "musicVolume");
    for (int i = 0; i < 2; i++) {
        unsigned char *name = names + i * 0x20, *k = slider_keys + i * 0x20;
        *(uintptr_t *)(name + 0x10) = (uintptr_t)name + strlen((char *)name), *(uintptr_t *)(name + 0x18) = (uintptr_t)name + 0x10;
        *(uintptr_t *)k = i ? (uintptr_t)key : (uintptr_t)"other", *(uintptr_t *)(k + 0x10) = *(uintptr_t *)k + 5;
        *(uintptr_t *)(k + 0x18) = *(uintptr_t *)k + 32;
    }
    g_mixer_menu = mixer_kept = calloc(1, 0x400);
    *(uint64_t *)g_mixer_menu = rc_slide + 0x10180c938;
    *(uintptr_t *)(g_mixer_menu + 0x308) = (uintptr_t)names, *(uintptr_t *)(g_mixer_menu + 0x310) = (uintptr_t)names + sizeof names;
    *(uintptr_t *)(g_mixer_menu + 0x320) = (uintptr_t)slider_keys;
    *(uintptr_t *)(g_mixer_menu + 0x328) = (uintptr_t)slider_keys + sizeof slider_keys;
    *(uint64_t *)g_slider = rc_slide + 0x101803f70;
    *(float *)(g_slider + 0xc8) = 0.0f, *(float *)(g_slider + 0xcc) = 100.0f;
    g_slider_at = (uintptr_t)g_slider;
    send_command("music 30", reply, sizeof reply);
    frame();
    check(g_music == 30.0f && g_slider_shows == 0, "not on its mixer's screen: just set");
    on_screen("MixerMenu");
    frame();
    send_command("music 31", reply, sizeof reply);
    frame();
    check(g_music == 31.0f && g_slider_value == 31.0f && g_slider_shows == 1 && g_slider_key == key,
          "its mixer open: its Music slider given the level, and shown there");
    *(uint64_t *)g_slider = 0xc1a55;  // (not a slider there)
    send_command("music 32", reply, sizeof reply);
    frame();
    check(g_music == 32.0f && g_slider_value == 31.0f && g_slider_shows == 1, "something else under its key: left alone");
    *(uint64_t *)g_slider = rc_slide + 0x101803f70, g_slider_in_map = 0;
    send_command("music 33", reply, sizeof reply);
    frame();
    check(g_music == 33.0f && g_slider_shows == 1, "no slider of that key: just set (and none added)");
    g_slider_in_map = 1;
    *(uint64_t *)g_mixer_menu = 0;  // (closed: let go)
    send_command("music 34", reply, sizeof reply);
    frame();
    check(g_music == 34.0f && g_slider_shows == 1, "closed: just set");
    send_command("music 101", reply, sizeof reply);
    check(!strncmp(reply, "riffloop error", 14), "no music volume past 100");
    send_command("music -1", reply, sizeof reply);
    check(!strncmp(reply, "riffloop error", 14), "or below 0");

    // The song's parts (kparts, kgains): two, mixed into the song's own blocks at their weights
    char parts_path[] = "/tmp/riffloop-parts-XXXXXX";
    int parts_fd = mkstemp(parts_path);
    uint32_t head[16] = {0};
    memcpy(head, "RSKPARTS", 8);
    head[2] = 1, head[3] = 4242, head[4] = 48000, head[5] = 2, head[6] = 1000, head[7] = 2;  // (version, file ID, rate,
    static int16_t samples[1000 * 2 * 2];                                                   // channels, frames, parts)
    for (int f = 0; f < 1000; f++)
        samples[4 * f] = 100, samples[4 * f + 1] = -100, samples[4 * f + 2] = 1000, samples[4 * f + 3] = 2000;
    check(write(parts_fd, head, sizeof head) == (ssize_t)sizeof head &&
          write(parts_fd, samples, sizeof samples) == (ssize_t)sizeof samples, "(a parts file)");
    close(parts_fd);
    static unsigned char info[16], item[0xb0], source[0x40];
    *(uint32_t *)(info + 4) = 4242;
    *(uintptr_t *)(item + 0xa8) = (uintptr_t)info;
    *(uintptr_t *)(source + 0x18) = (uintptr_t)item;
    *(uint32_t *)(source + 0x28) = 500;  // (where its block is)
    int16_t pcm[2 * 100];
    for (int i = 0; i < 200; i++)
        pcm[i] = 10000;
    submit(source, pcm, 100, 48000, 3);
    check(all_are(pcm, 100, 10000, 10000), "no parts: the song as it is");
    char command_text[600];
    snprintf(command_text, sizeof command_text, "kparts %s", parts_path);
    send_command(command_text, reply, sizeof reply);
    check(strstr(reply, " parts=4242:0") != NULL, "the parts mapped, said");
    submit(source, pcm, 100, 48000, 3);
    check(all_are(pcm, 100, 10000, 10000) && strstr((send_command("status", reply, sizeof reply), reply), " parts=4242:1"),
          "no weights yet: the song as it is (a block of it seen)");
    send_command("kgains 0.5 1 -0.5", reply, sizeof reply);
    for (int block = 0; block < 30; block++) {  // (moving to them over 50 ms: 2400 frames)
        for (int i = 0; i < 200; i++)
            pcm[i] = 10000;
        submit(source, pcm, 100, 48000, 3);
        if (block == 0)
            check(pcm[0] > 9990 && pcm[0] < 10000 && pcm[198] < pcm[0], "a change of weights: moving, not at once");
    }
    check(all_are(pcm, 100, 4600, 3900), "then mixed: the song at its weight, each part at its own");
    send_command("kgains 4 0 0", reply, sizeof reply);
    for (int block = 0; block < 80; block++) {
        for (int i = 0; i < 200; i++)
            pcm[i] = 10000;
        submit(source, pcm, 100, 48000, 3);
    }
    check(all_are(pcm, 100, 32767, 32767), "clipped to 16 bits");
    for (int i = 0; i < 200; i++)
        pcm[i] = 7;
    *(uint32_t *)(info + 4) = 4343;
    submit(source, pcm, 100, 48000, 3);
    check(all_are(pcm, 100, 7, 7), "another file's blocks: as they are");
    *(uint32_t *)(info + 4) = 4242;
    submit(source, pcm, 100, 44100, 3);
    check(all_are(pcm, 100, 7, 7), "another rate: as it is");
    *(uint32_t *)(source + 0x28) = 950;
    submit(source, pcm, 100, 48000, 3);
    check(all_are(pcm, 100, 7, 7), "past the parts' end: as it is");
    *(uint32_t *)(source + 0x28) = 500;
    send_command("kgains 1", reply, sizeof reply);  // (the song as it is: each part at 0)
    send_command("kparts /nowhere/at/all", reply, sizeof reply);
    check(!strncmp(reply, "riffloop error", 14), "a file that isn't there: an error (the one mapped kept)");
    send_command("kparts off", reply, sizeof reply);
    check(strstr(reply, " parts=0:0") != NULL, "none: said");
    submit(source, pcm, 100, 48000, 3);
    check(all_are(pcm, 100, 7, 7), "and the song as it is");
    unlink(parts_path);

    send_command("dance", reply, sizeof reply);
    check(!strncmp(reply, "riffloop error", 14), "so is what isn't a command");

#ifdef __linux__
    // A unix datagram's sent only when there's room for it: a client that never reads stops nothing
    check(stale_ino && lstat(sock_path, &st) == 0 && S_ISSOCK(st.st_mode) && st.st_ino != stale_ino,
          "a socket left there by a run before: replaced (and listened on, above)");
    int deaf = client();
    for (int i = 0; i < 200; i++)
        send(deaf, "status", 6, MSG_DONTWAIT);
    usleep(300000);
    send_command("status", reply, sizeof reply);
    check(!strncmp(reply, "riffloop hook=1", 15), "200 asks not read: another client still answered");
    close(deaf);

    // Stopped: its socket's file gone. Started again with a path too long for a unix socket: refused, said in the log
    void (*stop)(void) = (void (*)(void))(uintptr_t)dlsym(mod, "rearmed_mod_stop");
    int (*start)(const void *) = (int (*)(const void *))(uintptr_t)dlsym(mod, "rearmed_mod_start");
    check(stop && start, "(its start and stop)");
    stop();
    check(lstat(sock_path, &st) != 0, "stopped: its socket's file gone");
    char long_path[160];
    snprintf(long_path, sizeof long_path, "%s.%0120d", sock_path, 0);
    setenv("RS_RIFFLOOP_SOCKET", long_path, 1);
    char log_path[] = "/tmp/riffloop-log-XXXXXX";
    int log_fd = mkstemp(log_path), was = dup(2);
    fflush(stderr);
    dup2(log_fd, 2);
    start(NULL);
    fflush(stderr);
    dup2(was, 2);
    close(was);
    char log[1024] = "";
    ssize_t got = pread(log_fd, log, sizeof log - 1, 0);
    log[got > 0 ? got : 0] = 0;
    close(log_fd);
    unlink(log_path);
    check(strstr(log, "] can't listen on ") && strstr(log, "longer than 107 bytes") &&
              lstat(long_path, &st) != 0, "a path too long for a unix socket: refused, said in the log");
#endif
    return g_failed;
}
