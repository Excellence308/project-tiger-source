// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic roster identities. No network connection or account is required.
#include "../src/hle_net.c"
#include <assert.h>

void d1_log(const char* fmt, ...) {}

static void assert_rejected_clears(const char* s) {
    u8 buf[36];
    memset(buf, 0xaa, sizeof buf);
    assert(sceNpWebApiUtilityParseNpId(s, buf));
    for (int i = 0; i < 36; ++i) assert(!buf[i]);
}

int main(void) {
    u8 id[36], other[36];
    const char* player = "UGxheWVyQGExLnVzLm5wLnBsYXlzdGF0aW9uLm5ldA==";
    assert(!sceNpWebApiUtilityParseNpId(player, id));
    assert(!sceNpWebApiUtilityParseNpId("Player", other));
    assert(!memcmp(id, other, sizeof id) && !strcmp((char*)id, "Player"));
    for (int i = 6; i < 36; ++i) assert(!id[i]);
    assert(!sceNpWebApiUtilityParseNpId("QUJDQA", other));
    assert(!strcmp((char*)other, "QUJDQA"));
    assert(!sceNpWebApiUtilityParseNpId("YWJjZGVmZ2hpamtsbW5vcEBhMS51cy5ucC5wbGF5c3RhdGlvbi5uZXQ", other));
    assert(!sceNpCmpOnlineId((char*)other, "abcdefghijklmnop"));
    assert(sceNpCmpNpId((char*)other, "abcdefghijklmnoq"));
    assert(sceNpCmpOnlineId(NULL, "Player"));
    assert_rejected_clears("");
    assert_rejected_clears("abcdefghijklmnopq");
    assert_rejected_clears("QQBCQGExLnVzLm5wLnBsYXlzdGF0aW9uLm5ldA==");
    assert_rejected_clears("UGxheWVyQGExLnVzLm5wLnBsYXlzdGF0aW9uLm5ldA===junk");
    assert_rejected_clears("UGxheWVyQG5vdC50aGUuc2VydmljZQ==");
    assert_rejected_clears(NULL);
    assert(sceNpWebApiUtilityParseNpId("Player", NULL));
    puts("roster handles OK");
}
