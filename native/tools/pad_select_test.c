// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone synthetic SDL controller enumeration; no devices required.
#include "../src/pad_select.h"
#include <stdio.h>

static uint32_t seen[3], works;
static int calls;
static void* fake_open(uint32_t id) {
    if (calls < 3) seen[calls] = id;
    ++calls;
    return id == works ? &works : NULL;
}
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "failed: %s\n", #x); return 1; } } while (0)
int main(void) {
    uint32_t ids[] = {42, 9, 84};
    works = 9;
    CHECK(!d1_open_pad(ids, 3, NULL, fake_open) && calls == 1 && seen[0] == 42);
    calls = 0;
    CHECK(!d1_open_pad(ids, 3, "0", fake_open) && calls == 1);
    calls = 0;
    CHECK(d1_open_pad(ids, 3, "1", fake_open) == &works && calls == 2 && seen[0] == 42 && seen[1] == 9);
    calls = 0; works = 42;
    CHECK(d1_open_pad(ids, 3, "1", fake_open) == &works && calls == 1);
    calls = 0; works = 0;
    CHECK(!d1_open_pad(ids, 3, "1", fake_open) && calls == 3 && seen[2] == 84);
    calls = 0;
    CHECK(!d1_open_pad(NULL, 0, "1", fake_open) && !calls);
    puts("pad_select_test: PASS");
    return 0;
}
