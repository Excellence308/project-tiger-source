// SPDX-License-Identifier: GPL-2.0-or-later
// Offline: link with src/settings.c. Pass an empty writable temporary directory.
// Exercise exact user-directory lengths on both sides of the old buffer limit.
#define _GNU_SOURCE
#include "../src/settings.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef NDEBUG
#error "This regression needs assertions"
#endif
const char* g_userdir;
void d1_log(const char* fmt, ...) { (void)fmt; }
static void roundtrip(const char* dir) {
    g_userdir = dir;
    d1_settings_load();
    g_set.stats = 2;
    d1_settings_save();
    g_set.stats = 0;
    d1_settings_load();
    assert(g_set.stats == 2);
    // A round trip alone could succeed even if both operations used the same truncated name.
    size_t n = strlen(g_userdir) + sizeof "/settings.ini";
    char* expected = malloc(n);
    assert(expected);
    snprintf(expected, n, "%s/settings.ini", g_userdir);
    FILE* saved = fopen(expected, "r");
    assert(saved);
    fclose(saved);
    assert(unlink(expected) == 0);
    free(expected);
    size_t cn = strlen(g_userdir) + sizeof "/cvars.xml";
    char* cvars = malloc(cn);
    assert(cvars);
    snprintf(cvars, cn, "%s/cvars.xml", g_userdir);
    FILE* cf = fopen(cvars, "r");
    assert(cf);
    fclose(cf);
    assert(unlink(cvars) == 0);
    free(cvars);
}
int main(int argc, char** argv) {
    assert(argc == 2);
    char dir[800];
    assert(strlen(argv[1]) < 200);
    strcpy(dir, argv[1]);
    const size_t root = strlen(dir);
    const size_t goals[] = {498, 499, 650};
    for (size_t i = 0; i < sizeof goals / sizeof goals[0]; ++i) {
        size_t len = root;
        while (len < goals[i]) {
            size_t n = goals[i] - len;
            if (n > 110) n = 100;
            assert(n >= 2);
            dir[len++] = '/';
            memset(dir + len, 'a' + (int)i, n - 1);
            len += n - 1;
            dir[len] = 0;
            assert(mkdir(dir, 0700) == 0);
        }
        roundtrip(dir);
        // An unexpected truncated destination or leftover .tmp would make rmdir fail.
        while (len > root) {
            assert(rmdir(dir) == 0);
            char* slash = strrchr(dir, '/');
            assert(slash);
            *slash = 0;
            len = strlen(dir);
        }
    }
    return 0;
}
