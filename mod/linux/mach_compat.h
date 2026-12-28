// Apple's <mach/mach.h> and <mach/mach_vm.h> for Linux, as far as riffloop uses them: the game's memory read
// without a fault (process_vm_readv on this process), and what is mapped where (/proc/self/maps). From
// rearmed-mods' Linux compat (linux/compat.c, compat/mach; MIT: LICENSE here), here in one header of static functions: riffloop
// is one file, built with -fvisibility of its own.
#ifndef RIFFLOOP_MACH_COMPAT_H
#define RIFFLOOP_MACH_COMPAT_H

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>

typedef int kern_return_t;
typedef unsigned int mach_port_t, vm_map_t, mach_msg_type_number_t;
typedef uint64_t mach_vm_address_t, mach_vm_size_t;
typedef int vm_prot_t, vm_region_flavor_t, boolean_t;
typedef int *vm_region_info_t;
#define KERN_SUCCESS 0
#define KERN_INVALID_ADDRESS 1
#define VM_PROT_NONE 0
#define VM_PROT_READ 1
#define VM_PROT_WRITE 2
#define VM_PROT_EXECUTE 4

typedef struct {
    vm_prot_t protection, max_protection;
    unsigned int inheritance;
    boolean_t shared, reserved;
    uint64_t offset;
    int behavior;
    unsigned short user_wired_count;
} vm_region_basic_info_data_64_t;
#define VM_REGION_BASIC_INFO_64 9
#define VM_REGION_BASIC_INFO_COUNT_64 ((mach_msg_type_number_t)(sizeof(vm_region_basic_info_data_64_t) / sizeof(int)))

#define mach_task_self() ((mach_port_t)1)
#define vm_page_size ((size_t)sysconf(_SC_PAGESIZE))
#ifndef MINCORE_INCORE
#define MINCORE_INCORE 1  // (Linux's mincore: bit 0, the page resident)
#endif

// size bytes at address copied to data: KERN_SUCCESS when all of them were; the kernel copies from this process's
// own memory as from another's, and answers a part that isn't there with an error where a plain read would fault
static kern_return_t mach_vm_read_overwrite(vm_map_t task, mach_vm_address_t address, mach_vm_size_t size,
                                            mach_vm_address_t data, mach_vm_size_t *got) {
    (void)task;
    struct iovec to = {(void *)(uintptr_t)data, (size_t)size}, from = {(void *)(uintptr_t)address, (size_t)size};
    ssize_t n = size ? process_vm_readv(getpid(), &to, 1, &from, 1, 0) : 0;
    if (got)
        *got = n > 0 ? (mach_vm_size_t)n : 0;
    return n == (ssize_t)size ? KERN_SUCCESS : KERN_INVALID_ADDRESS;
}

// The mappings, from /proc/self/maps, read once for a walk through them: a walk asks for rising addresses a moment
// apart, so the list is read again when an address is below the one before it or the list is 50 ms old. A device's
// mapping (a path in /dev/: the GPU's memory) and the kernel's own ([vvar], [vsyscall]) are left out: nothing of the
// game's is there, and a read of a GPU's can be slow.
typedef struct {
    uint64_t lo, hi;
    int protection;
} rl_mapping;
static pthread_mutex_t g_maps_lock = PTHREAD_MUTEX_INITIALIZER;
static rl_mapping *g_maps;
static size_t g_nmaps, g_maps_room;
static uint64_t g_maps_last;
static double g_maps_read;

static double maps_seconds(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static void read_maps(void) {
    FILE *f = fopen("/proc/self/maps", "re");
    g_nmaps = 0;
    if (!f)
        return;
    char line[1024];
    while (fgets(line, sizeof line, f)) {
        unsigned long long lo, hi;
        char p[5] = "";
        int name = 0;
        if (sscanf(line, "%llx-%llx %4s %*s %*s %*s %n", &lo, &hi, p, &name) < 3)
            continue;
        const char *path = name > 0 ? line + name : "";
        if (!strncmp(path, "/dev/", 5) || !strncmp(path, "[vvar", 5) || !strncmp(path, "[vsyscall]", 10))
            continue;
        if (g_nmaps == g_maps_room) {
            size_t room = g_maps_room ? 2 * g_maps_room : 512;
            rl_mapping *m = realloc(g_maps, room * sizeof *m);
            if (!m)
                break;
            g_maps = m, g_maps_room = room;
        }
        g_maps[g_nmaps++] = (rl_mapping){lo, hi, (p[0] == 'r' ? VM_PROT_READ : 0) | (p[1] == 'w' ? VM_PROT_WRITE : 0) |
                                                     (p[2] == 'x' ? VM_PROT_EXECUTE : 0)};
    }
    fclose(f);
    g_maps_read = maps_seconds();
}

// The mapping that holds *address, or the next one after it: its start and size, and what it allows. An error past
// the last one (and for any flavor but VM_REGION_BASIC_INFO_64)
static kern_return_t mach_vm_region(vm_map_t task, mach_vm_address_t *address, mach_vm_size_t *size,
                                    vm_region_flavor_t flavor, vm_region_info_t info, mach_msg_type_number_t *count,
                                    mach_port_t *object) {
    (void)task, (void)count;
    if (flavor != VM_REGION_BASIC_INFO_64 || !address || !size || !info)
        return KERN_INVALID_ADDRESS;
    kern_return_t r = KERN_INVALID_ADDRESS;
    pthread_mutex_lock(&g_maps_lock);
    if (!g_nmaps || *address < g_maps_last || maps_seconds() - g_maps_read > 0.05)
        read_maps();
    g_maps_last = *address;
    size_t lo = 0, hi = g_nmaps;  // (the first mapping that ends after the address)
    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (g_maps[mid].hi > *address)
            hi = mid;
        else
            lo = mid + 1;
    }
    if (lo < g_nmaps) {
        vm_region_basic_info_data_64_t *out = (vm_region_basic_info_data_64_t *)info;
        memset(out, 0, sizeof *out);
        out->protection = out->max_protection = g_maps[lo].protection;
        *address = g_maps[lo].lo, *size = g_maps[lo].hi - g_maps[lo].lo;
        if (object)
            *object = 0;
        r = KERN_SUCCESS;
    }
    pthread_mutex_unlock(&g_maps_lock);
    return r;
}

#endif
