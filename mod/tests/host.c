// Stands in for the game for riffloop: it has the runtime's hook functions (by name; built with BY_ADDRESS, by
// address only, as the 1.3.0 release), loads the mod, and calls its hooks as the game would: Riff Repeater's speed
// asked for (the playback controller in rbx), and frames. Commands go to the mod over UDP, as rs-keylights sends
// them. Prints what it checks; exits 1 on a failure.
#include <arpa/inet.h>
#include <dlfcn.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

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
static const char *g_points[] = {"rr_loop_range", "game_frame", "rr_speed_ratio", NULL};  // (this "build"'s)
static uint64_t g_addresses[] = {0x1004341a0, 0x10017a020, 0x1002ddd70};  // (the same points' addresses)
uint64_t rc_slide = 0x5000;  // (the runtime's: the image's addresses to the host's)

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

static void send_command(const char *text, char *reply, size_t size) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(atoi(getenv("RS_RIFFLOOP_PORT"))),
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    struct timeval wait = {2, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof wait);
    sendto(fd, text, strlen(text), 0, (struct sockaddr *)&to, sizeof to);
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
    if (argc != 2 || !dlopen(argv[1], RTLD_NOW | RTLD_GLOBAL)) {
        fprintf(stderr, "usage: riffloop_host riffloop.dylib (%s)\n", dlerror());
        return 2;
    }
    char reply[256];
    static unsigned char ctl[0x600];
    static song_t song, other;
    song_make(&song, 0x50e6);
    song_make(&other, 0x50e6);
    *(uint64_t *)ctl = 0xc1a55;  // (its class)
    *(float *)(ctl + 0x4dc) = 50.0f;
    *(uintptr_t *)(ctl + 0x90) = (uintptr_t)song.song;

    check(hook("rr_speed_ratio") >= 0 && hook("game_frame") >= 0, "it hooks Riff Repeater's speed and the frames");
    send_command("status", reply, sizeof reply);
    check(!strcmp(reply, "riffloop hook=1 riff=0 loop=- ctl=0 phrases=-"), reply);
    speed(0x1002b0000, ctl);  // (from elsewhere: not it)
    send_command("loop 42.5 75.5", reply, sizeof reply);
    frame();
    check(as_it_was(&song), "no song seen yet: nothing changed");
    speed(0x1004368bb, ctl);  // (the controller in rbx)
    frame();
    check(start_of(&song, 4) == 42.5f && end_of(&song, 3) == 42.5f && end_of(&song, 8) == 75.5f &&
          start_of(&song, 9) == 75.5f, "the range as phrases of their own: 5 to 9, their neighbours meeting them");
    check(start_of(&song, 5) == 48.0f && end_of(&song, 4) == 48.0f, "the phrases inside it as they were");
    send_command("status", reply, sizeof reply);
    check(!strcmp(reply, "riffloop hook=1 riff=1 loop=42.500,75.500 ctl=1 t=50.000 phrases=5-9"), reply);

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

    send_command("loop 20 10", reply, sizeof reply);
    check(!strncmp(reply, "riffloop error", 14), "an end before the start is refused");
    send_command("dance", reply, sizeof reply);
    check(!strncmp(reply, "riffloop error", 14), "so is what isn't a command");
    return g_failed;
}
