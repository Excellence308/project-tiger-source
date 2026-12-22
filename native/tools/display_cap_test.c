// SPDX-License-Identifier: GPL-2.0-or-later
// No saved cap and an explicit Max must survive as different settings.
#include "../src/settings.h"
#include <assert.h>

const char* g_userdir;
void d1_log(const char* fmt, ...) {}

int main(int argc, char** argv) {
    assert(argc == 2);
    g_userdir = argv[1];
    d1_settings_load();
    assert(g_set.fps == -1);
    const int rates[] = {240, 0, 60};
    for (unsigned i = 0; i < sizeof rates / sizeof rates[0]; i++) {
        g_set.fps = rates[i];
        d1_settings_save();
        g_set.fps = -1;
        d1_settings_load();
        assert(g_set.fps == rates[i]);
    }
    puts("display_cap_test: PASS");
}
