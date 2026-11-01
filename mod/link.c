// riffloop: an RS Re-ARMed mod that makes a range of your own, to the millisecond, a phrase of its own for Riff
// Repeater to loop: rs-keylights' A-B loop (set on its Launchkey), or anything else that sends it one.
//
// Riff Repeater loops the phrases picked in its menu, from the first one's start to the last one's end, as the
// song's table of its phrases (as played) has them when they're picked. While a range is set, that table has it as
// phrases of their own: the phrase it starts in starts at its start (the phrase before ending there, so nothing's
// lost), and the phrase it ends in ends at its end (the next starting there). Picked in Riff Repeater, it loops just
// that, the game doing the rest (its count-in, rewind, Accelerator and Leveller); the table's put back as it was
// once the range is off, or another song plays. Riff Repeater keeps the times it was given as they're picked:
// moving the range, pick it again.
//
// The song is found from the song's playback controller, seen as the game asks for Riff Repeater's speed (the
// rr_speed_ratio hook point); its table is changed on the game's thread (game_frame), so any RS Re-ARMed with mods
// (1.2.0 and later) will do.
//
// Set over UDP on 127.0.0.1, port 9939 (RS_RIFFLOOP_PORT), a command a datagram:
//   loop A B   the range, from A to B (seconds into the song, A before B)
//   off        none: the song's phrases as they were
//   status     nothing changed
// Each is answered, to the sender, with the state: "riffloop hook=1 riff=1 loop=12.500,20.250 ctl=1 t=13.204
// phrases=5-6", hook=0 meaning the game hasn't the hook points it needs (not an RS Re-ARMed with mods), riff whether
// the range is phrases of its own now (phrases: which, from 1), loop "-" without a range, and t where the song is
// (ctl=0: no song seen yet). What it does goes to the game's log (logs/last-run.log).
#include <arpa/inet.h>
#include <dlfcn.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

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

// The head of the runtime's rc_ctx (runtime/rc.h): the guest's registers, rax rcx rdx rbx rsp rbp rsi rdi ...
typedef struct {
    uint64_t r[16];
} guest_regs;
enum { RBX = 3, RSP = 4 };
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
    g_first = from, g_last = to;
    fprintf(stderr, LOG_PREFIX "%.3f-%.3f s: phrases %d-%d now (pick them in Riff Repeater)\n", g_a, g_b, from + 1,
            to + 1);
}

// Once a frame, on the game's thread: the song's table with the range as phrases of their own (made again as it
// moves, or another song plays), or as it was
static int frame_pre(void *c, void *user) {
    (void)c, (void)user;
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
    pthread_mutex_unlock(&g_lock);
    return 0;
}

static void state(char *out, size_t size) {
    pthread_mutex_lock(&g_lock);
    char loop[48] = "-", seen[48] = "ctl=0", made[24] = "-";
    if (g_on)
        snprintf(loop, sizeof loop, "%.3f,%.3f", g_a, g_b);
    uintptr_t ctl = controller();
    if (ctl)
        snprintf(seen, sizeof seen, "ctl=1 t=%.3f", *(float *)(ctl + SONG_TIME));
    int riff = g_on && g_first >= 0 && g_made_a == g_a && g_made_b == g_b;
    if (riff)
        snprintf(made, sizeof made, "%d-%d", g_first + 1, g_last + 1);
    snprintf(out, size, "riffloop hook=%d riff=%d loop=%s %s phrases=%s", g_hooked, riff, loop, seen, made);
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
    return strncmp(text, "status", 6) ? -1 : 0;
}

static void *listen_for_commands(void *arg) {
    int fd = (int)(intptr_t)arg;
    for (;;) {
        char text[256], reply[256];
        struct sockaddr_in from;
        socklen_t length = sizeof from;
        ssize_t n = recvfrom(fd, text, sizeof text - 1, 0, (struct sockaddr *)&from, &length);
        if (n < 0)
            continue;
        text[n] = 0;
        if (command(text) < 0)
            snprintf(reply, sizeof reply, "riffloop error: not a command: %.100s", text);
        else
            state(reply, sizeof reply);
        sendto(fd, reply, strlen(reply), 0, (struct sockaddr *)&from, length);
    }
    return NULL;
}

// A hook point added by name (the game's rc_hook_add_name), else by its address (rc_hook_add); 0, or -1
static int hook(const char *name, uint64_t vmaddr, pre_fn pre, post_fn post) {
    hook_add_name_fn by_name = (hook_add_name_fn)dlsym(RTLD_DEFAULT, "rc_hook_add_name");
    if (by_name)
        return by_name(name, pre, post, NULL);
    hook_add_fn by_address = (hook_add_fn)dlsym(RTLD_DEFAULT, "rc_hook_add");
    return by_address ? by_address(vmaddr, pre, post, NULL) : -1;
}

__attribute__((constructor)) static void riffloop_start(void) {
    uint64_t *slide = dlsym(RTLD_DEFAULT, "rc_slide");
    if (!slide || (!dlsym(RTLD_DEFAULT, "rc_hook_add_name") && !dlsym(RTLD_DEFAULT, "rc_hook_add"))) {
        fprintf(stderr, LOG_PREFIX "not an RS Re-ARMed game with mods (1.2.0 or later): off\n");
        return;
    }
    g_slide = *slide;
    g_hooked = hook("rr_speed_ratio", RR_SPEED_RATIO, speed_pre, NULL) == 0 &&
               hook("game_frame", GAME_FRAME, frame_pre, NULL) == 0;
    if (!g_hooked)
        fprintf(stderr, LOG_PREFIX "this build hasn't the rr_speed_ratio and game_frame hook points: off\n");
    const char *port_text = getenv("RS_RIFFLOOP_PORT");
    int port = port_text ? atoi(port_text) : DEFAULT_PORT;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in at = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port),
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    if (fd < 0 || bind(fd, (struct sockaddr *)&at, sizeof at) < 0) {
        fprintf(stderr, LOG_PREFIX "can't listen on 127.0.0.1:%d\n", port);
        if (fd >= 0)
            close(fd);
        return;
    }
    pthread_t thread;
    pthread_create(&thread, NULL, listen_for_commands, (void *)(intptr_t)fd);
    pthread_detach(thread);
    fprintf(stderr, LOG_PREFIX "listening on 127.0.0.1:%d%s\n", port, g_hooked ? "" : " (but off: see above)");
}
