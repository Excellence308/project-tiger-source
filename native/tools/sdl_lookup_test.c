// SPDX-License-Identifier: GPL-2.0-or-later
// Link the real SDL loader to an in-memory symbol lookup. No SDL or window is opened.
#define _GNU_SOURCE
#include <assert.h>
#ifdef NDEBUG
#error assertions required
#endif
#include <dlfcn.h>
#include <stdlib.h>
#include <string.h>
static const char *missing;
static unsigned unused_requests;
static int token;
static void *library(const char *name,int flags) { (void)name; (void)flags; return &token; }
static void *symbol(void *lib,const char *name) {
    assert(lib==&token);
    if(!strcmp(name,"SDL_GetRelativeMouseState")) unused_requests++;
    return !strcmp(name,missing) ? NULL : (void *)&token; // pointers are only queried, never called
}
#define dlopen library
#define dlsym symbol
#include "../src/input.c"
#undef dlsym
#undef dlopen
void d1_log(const char *fmt,...) { (void)fmt; }
int main(void) {
    unsetenv("D1_ITEMS_URL");
    missing="SDL_GetRelativeMouseState";
    assert(load_sdl() && !unused_requests);
    missing="SDL_PollEvent";
    assert(!load_sdl()); // the event-based motion path still needs the event poller
    missing="SDL_SetWindowRelativeMouseMode"; assert(!load_sdl());
    missing="SDL_GetKeyboardState"; assert(!load_sdl());
    missing="SDL_WaitEventTimeout"; assert(load_sdl()); // optional: polling fallback
    puts("PASS: the unused SDL poller is not required, the real event source still is");
    return 0;
}
