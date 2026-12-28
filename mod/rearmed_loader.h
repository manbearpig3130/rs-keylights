// The loader's side of a reloadable mod (loader.c): a mod in the mods folder's live/ folder is loaded by the loader,
// and loaded again, while the game runs, each time its file changes (make install, say).
//
// Such a mod exports
//   int rearmed_mod_start(const rearmed_loader_api *loader);   0, or -1 (it isn't started)
//   void rearmed_mod_stop(void);
// and adds its hooks with loader->hook instead of the runtime's rc_hook_add_name / rc_hook_add (the loader holds
// the runtime's, which can't be taken off, and passes each call on to the mods loaded now). rearmed_mod_stop must
// leave nothing of the mod running or pointing at it: its threads joined, its sockets closed, what it changed in
// the game put back. Its hooks are taken off before it's called, and no hook of it is running then.
//
// The same mod can still be loaded by the game (in the mods folder itself, its constructor starting it): its
// constructor does nothing while the loader's there (dlsym(RTLD_DEFAULT, "rearmed_loader")), the loader starting it.
#ifndef REARMED_LOADER_H
#define REARMED_LOADER_H

#include <stdint.h>

#define REARMED_LOADER_VERSION 1

typedef int (*rearmed_pre_fn)(void *c, void *user);    // as the runtime's: nonzero, it's done the call itself
typedef void (*rearmed_post_fn)(void *c, void *user);

typedef struct rearmed_loader_api {
    int version;  // REARMED_LOADER_VERSION
    // Hooks for the hook point `name` (its mac-x64 image address too, for builds without names); either may be
    // NULL. 0, or -1 if the game hasn't that hook point (or the loader's hooks are full)
    int (*hook)(const char *name, uint64_t vmaddr, rearmed_pre_fn pre, rearmed_post_fn post, void *user);
} rearmed_loader_api;

#endif
