// SPDX-License-Identifier: GPL-2.0-or-later
// Offline body-reader regression. The fake recv never opens a socket.
#define _GNU_SOURCE
#include <sys/socket.h>
#include <assert.h>
#include <errno.h>
#include <string.h>
#ifdef NDEBUG
#error "This regression needs assertions"
#endif
static const char* wire;
static size_t wire_left, segment;  // segment: at most this much per recv, 0 = all of it
static int terminal, interrupt_once;
static ssize_t scripted_recv(int fd, void* buf, size_t n, int flags) {
    (void)fd; (void)flags;
    if (interrupt_once) { interrupt_once = 0; errno = EINTR; return -1; }
    if (wire_left) {
        size_t len = wire_left;
        if (len > n) len = n;
        if (segment && len > segment) len = segment;
        memcpy(buf, wire, len);
        wire += len;
        wire_left -= len;
        return (ssize_t)len;
    }
    errno = ECONNRESET;
    return terminal;
}
#define recv scripted_recv
#include "../src/hle_net.c"
#undef recv
static HttpObj request;
static void start(const char* bytes, int declared, int chunked, int result) {
    free(request.buf);
    request = (HttpObj){ .kind=3, .refs=1, .lock=PTHREAD_MUTEX_INITIALIZER, .fd=-1, .status=200, .has_len=declared>=0,
                         .resp_len=declared<0 ? 0 : (u64)declared, .resp_chunked=chunked };
    http[1] = &request;
    wire = bytes;
    wire_left = strlen(bytes);
    terminal = result;
    interrupt_once = 0;
}
int main(void) {
    u8 b[16];
    start("abc", 3, 0, 0); interrupt_once = 1;
    assert(sceHttpReadData(1,b,sizeof b)==3 && !memcmp(b,"abc",3));
    assert(sceHttpReadData(1,b,sizeof b)==0);
    // An answer that arrives in pieces is read whole, and not past its length.
    segment = 2;
    start("abcdef", 5, 0, 0);
    assert(sceHttpReadData(1,b,sizeof b)==5 && !memcmp(b,"abcde",5) && sceHttpReadData(1,b,sizeof b)==0);
    start("abcdef", -1, 0, 0);
    assert(sceHttpReadData(1,b,3)==3 && sceHttpReadData(1,b,sizeof b)==3 && !memcmp(b,"def",3));
    segment = 0;
    start("ab", 3, 0, 0);
    assert(sceHttpReadData(1,b,sizeof b)==2);
    assert(sceHttpReadData(1,b,sizeof b)==HTTP_ERR_BAD_RESPONSE);
    assert(sceHttpReadData(1,b,sizeof b)==HTTP_ERR_BAD_RESPONSE);
    start("ab", -1, 0, 0);
    assert(sceHttpReadData(1,b,sizeof b)==2 && sceHttpReadData(1,b,sizeof b)==0);
    start("", -1, 0, -1);
    assert(sceHttpReadData(1,b,sizeof b)==HTTP_ERR_NETWORK);
    start("3\r\nab", -1, 1, -1);
    assert(sceHttpReadData(1,b,sizeof b)==2 && !memcmp(b,"ab",2));
    assert(sceHttpReadData(1,b,sizeof b)==HTTP_ERR_NETWORK);
    start("2\r\nab\r\n0\r\n\r\n", -1, 1, 0);
    assert(sceHttpReadData(1,b,sizeof b)==2 && sceHttpReadData(1,b,sizeof b)==0);
    start("2\r\nab", -1, 1, 0);
    assert(sceHttpReadData(1,b,sizeof b)==2 && sceHttpReadData(1,b,sizeof b)==HTTP_ERR_BAD_RESPONSE);
    start("2\r\nab\r\n0\r\nX-Info: ok\r\n\r\n", -1, 1, 0);
    assert(sceHttpReadData(1,b,sizeof b)==2 && sceHttpReadData(1,b,sizeof b)==0);
    start("2\r\nab\r\n0\r\nX-Info: ok\r\n", -1, 1, 0);
    assert(sceHttpReadData(1,b,sizeof b)==2 && !memcmp(b,"ab",2));
    assert(sceHttpReadData(1,b,sizeof b)==HTTP_ERR_BAD_RESPONSE);
    assert(sceHttpReadData(1,b,sizeof b)==HTTP_ERR_BAD_RESPONSE);
    start("0\r\n", -1, 1, -1);
    assert(sceHttpReadData(1,b,sizeof b)==HTTP_ERR_NETWORK);
    assert(sceHttpReadData(1,b,sizeof b)==HTTP_ERR_NETWORK);
    start("not-hex\r\n\r\n", -1, 1, 0);
    assert(sceHttpReadData(1,b,sizeof b)==HTTP_ERR_BAD_RESPONSE);
    start("2;ext=yes\r\nab\r\n0junk\r\n\r\n", -1, 1, 0);
    assert(sceHttpReadData(1,b,sizeof b)==2);
    assert(sceHttpReadData(1,b,sizeof b)==HTTP_ERR_BAD_RESPONSE);
    start("0;ext=yes\r\n\r\n", -1, 1, 0);
    assert(sceHttpReadData(1,b,sizeof b)==0);
    static const char nul_size[] = "0\0junk\r\n\r\n";
    start(nul_size, -1, 1, 0); wire_left = sizeof nul_size - 1;
    assert(sceHttpReadData(1,b,sizeof b)==HTTP_ERR_BAD_RESPONSE);
    start("0\r0\r\n\r\n", -1, 1, 0);
    assert(sceHttpReadData(1,b,sizeof b)==HTTP_ERR_BAD_RESPONSE);
    char long_line[144];
    memset(long_line, '0', 130);
    strcpy(long_line + 130, "junk\r\n\r\n");
    start(long_line, -1, 1, 0);
    assert(sceHttpReadData(1,b,sizeof b)==HTTP_ERR_BAD_RESPONSE);
    u64 n;
    assert(chunk_size("Ab", &n) && n==171);
    assert(!chunk_size("-1", &n) && !chunk_size("+0", &n) && !chunk_size("0x1", &n));
    assert(!chunk_size("10000000000000000", &n));
    free(request.buf);
    return 0;
}
