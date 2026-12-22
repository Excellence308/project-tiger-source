// SPDX-License-Identifier: GPL-2.0-or-later
// Synthetic unit tests for native/src/hle_net.c:
//   1. D1_NET_CONTAINED + D1_NET_CONTAINED_IP hostname resolution (Destiny/Bungie/PSN/Demonware)
//   2. D1_NET_LOW_PORT_OFFSET privileged port rewriting (< 1024) on local connects + external refuse
//   3. O(1) EpEntry epoll dispatch & microsecond timeouts
//   4. HTTP/1.1 keep-alive connection reuse across sequential requests + refcounted lifecycle
#define _GNU_SOURCE
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "../src/hle_net.c"

int g_verbose;
static __thread int g_test_errno;
int* d1_guest_errno(void) { return &g_test_errno; }
int d1_errno_to_bsd(int e) { return e; }
void d1_log(const char* fmt, ...) { (void)fmt; }
const char* d1_user_name(void) { return "TestGuardian"; }
int d1_shadnet_token(char* out, size_t cap) { (void)out; (void)cap; return 0; }
void d1_sysevent_push(u32 type, const void* param, size_t n) { (void)type; (void)param; (void)n; }

static void make_guest_addr(u8 out[16], const char* ip, u16 port) {
    memset(out, 0, 16);
    out[0] = 16;
    out[1] = 2; // AF_INET
    u16 np = htons(port);
    memcpy(out + 2, &np, 2);
    struct in_addr a;
    assert(inet_pton(AF_INET, ip, &a) == 1);
    memcpy(out + 4, &a.s_addr, 4);
}

static void assert_resolves_to(const char* host, const char* expected_ip) {
    u32 addr = 0;
    assert(sceNetResolverStartNtoa(1, host, &addr, 0, 0, 0) == 0);
    char got[32] = {0};
    assert(inet_ntop(AF_INET, &addr, got, sizeof got) != NULL);
    assert(strcmp(got, expected_ip) == 0);
}

static void test_contained_resolver(void) {
    unsetenv("D1_NET_REDIRECT");
    unsetenv("D1_NET_HOSTS");
    unsetenv("D1_NET_CONTAINED_IP");
    setenv("D1_NET_CONTAINED", "1", 1);

    assert_resolves_to("www.bungie.net", "127.0.0.1");
    assert_resolves_to("help.bungie.net", "127.0.0.1");
    assert_resolves_to("signon.deadorbit.net", "127.0.0.1");
    assert_resolves_to("www1.signon.gravityshavings.net", "127.0.0.1");
    assert_resolves_to("auth.api.np.ac.playstation.net", "127.0.0.1");
    assert_resolves_to("s.ac.playstation.net", "127.0.0.1");
    assert_resolves_to("stun.us.demonware.net", "127.0.0.1");
    assert_resolves_to("auth.api.sonyentertainmentnetwork.com", "127.0.0.1");
    assert_resolves_to("localhost", "127.0.0.1");

    // Non-Destiny external domain must not leak out when contained.
    u32 bad = 0;
    assert(sceNetResolverStartNtoa(1, "external.example.invalid", &bad, 0, 0, 0) != 0);

    // Custom D1_NET_CONTAINED_IP
    setenv("D1_NET_CONTAINED_IP", "127.77.0.2", 1);
    assert_resolves_to("www.bungie.net", "127.77.0.2");
    assert_resolves_to("signon.deadorbit.net", "127.77.0.2");
    assert_resolves_to("auth.api.np.ac.playstation.net", "127.77.0.2");

    // Direct IP form D1_NET_CONTAINED=127.77.0.9 (used by launchers)
    unsetenv("D1_NET_CONTAINED_IP");
    setenv("D1_NET_CONTAINED", "127.77.0.9", 1);
    assert_resolves_to("www.bungie.net", "127.77.0.9");
    assert_resolves_to("stun.eu.demonware.net", "127.77.0.9");
}

static void test_low_port_offset_and_refuse(void) {
    const u16 offset = 20000;
    setenv("D1_NET_CONTAINED", "1", 1);
    setenv("D1_NET_CONTAINED_IP", "127.0.0.1", 1);
    setenv("D1_NET_LOW_PORT_OFFSET", "20000", 1);

    // Bind a real TCP listener on 127.0.0.1:(offset + guest_port) with guest_port < 1024.
    int srv = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    assert(srv >= 0);
    int one = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    u16 guest_port = 0;
    for (u16 p = 80; p < 1000; p++) {
        struct sockaddr_in sa = {.sin_family = AF_INET, .sin_port = htons((u16)(p + offset))};
        inet_pton(AF_INET, "127.0.0.1", &sa.sin_addr);
        if (bind(srv, (struct sockaddr*)&sa, sizeof sa) == 0) {
            guest_port = p;
            break;
        }
    }
    assert(guest_port > 0 && guest_port < 1024);
    assert(listen(srv, 4) == 0);

    // Connect to 127.0.0.1:guest_port -> rewritten to 127.0.0.1:(guest_port + 20000)
    int c1 = sceNetSocket("low1", 2, 1, 0);
    assert(c1 >= 0);
    u8 ga[16];
    make_guest_addr(ga, "127.0.0.1", guest_port);
    assert(sceNetConnect(c1, ga, 16) == 0);
    int a1 = accept4(srv, NULL, NULL, SOCK_CLOEXEC);
    assert(a1 >= 0);
    close(a1);
    sceNetSocketClose(c1);

    // Connect to lab IP 10.77.0.2:guest_port -> lab_swap to 127.0.0.1 + offset to guest_port + 20000
    int c2 = sceNetSocket("low2", 2, 1, 0);
    assert(c2 >= 0);
    make_guest_addr(ga, "10.77.0.2", guest_port);
    assert(sceNetConnect(c2, ga, 16) == 0);
    int a2 = accept4(srv, NULL, NULL, SOCK_CLOEXEC);
    assert(a2 >= 0);
    close(a2);
    sceNetSocketClose(c2);
    close(srv);

    // Ports >= 1024 must NOT be shifted.
    int hi_srv = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    assert(hi_srv >= 0);
    struct sockaddr_in hsa = {.sin_family = AF_INET, .sin_port = 0};
    inet_pton(AF_INET, "127.0.0.1", &hsa.sin_addr);
    assert(bind(hi_srv, (struct sockaddr*)&hsa, sizeof hsa) == 0);
    socklen_t hl = sizeof hsa;
    assert(getsockname(hi_srv, (struct sockaddr*)&hsa, &hl) == 0);
    u16 hi_port = ntohs(hsa.sin_port);
    assert(hi_port >= 1024);
    assert(listen(hi_srv, 2) == 0);

    int c3 = sceNetSocket("hi", 2, 1, 0);
    assert(c3 >= 0);
    make_guest_addr(ga, "127.0.0.1", hi_port);
    assert(sceNetConnect(c3, ga, 16) == 0);
    int a3 = accept4(hi_srv, NULL, NULL, SOCK_CLOEXEC);
    assert(a3 >= 0);
    close(a3);
    sceNetSocketClose(c3);
    close(hi_srv);

    // External non-loopback numeric IP must be refused in contained mode.
    int c4 = sceNetSocket("ext", 2, 1, 0);
    assert(c4 >= 0);
    make_guest_addr(ga, "198.51.100.1", 443);
    assert(sceNetConnect(c4, ga, 16) == (s32)(0x80410100u | 61u));
    sceNetSocketClose(c4);

    unsetenv("D1_NET_LOW_PORT_OFFSET");
}

static void test_epoll_o1_and_us_timeout(void) {
    int sv[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) == 0);
    s32 ep = sceNetEpollCreate("test", 0);
    assert(ep >= 0);

    GEpollEvent ev = {.events = 1 /* EPOLLIN */, .data = 0x1122334455667788ull};
    assert(sceNetEpollControl(ep, 1 /* ADD */, sv[0], &ev) == 0);

    GEpollEvent out[4];
    assert(sceNetEpollWait(ep, out, 4, 500) == 0); // 500 us timeout, idle

    char b = 'x';
    assert(write(sv[1], &b, 1) == 1);
    assert(sceNetEpollWait(ep, out, 4, 50000) == 1);
    assert(out[0].ident == (u64)sv[0]);
    assert(out[0].data == 0x1122334455667788ull);
    assert((out[0].events & 1) != 0);

    ev.data = 0xAABBCCDDEEFF0011ull;
    assert(sceNetEpollControl(ep, 2 /* MOD */, sv[0], &ev) == 0);
    assert(sceNetEpollWait(ep, out, 4, 50000) == 1);
    assert(out[0].ident == (u64)sv[0]);
    assert(out[0].data == 0xAABBCCDDEEFF0011ull);

    assert(sceNetEpollControl(ep, 3 /* DEL */, sv[0], NULL) == 0);
    assert(sceNetEpollDestroy(ep) == 0);
    close(sv[0]);
    close(sv[1]);
}

// ---- HTTP/1.1 keep-alive connection reuse test ----
typedef struct {
    int listen_fd;
    atomic_int accepts;
    atomic_int requests;
} HttpSrv;

static int read_http_req_head(int fd, char* buf, size_t cap) {
    size_t n = 0;
    while (n + 1 < cap) {
        ssize_t r = recv(fd, buf + n, 1, 0);
        if (r <= 0) return -1;
        n += (size_t)r;
        buf[n] = 0;
        if (n >= 4 && !memcmp(buf + n - 4, "\r\n\r\n", 4)) return (int)n;
    }
    return -1;
}

static void* http_keepalive_server(void* arg) {
    HttpSrv* s = arg;
    for (;;) {
        int c = accept4(s->listen_fd, NULL, NULL, SOCK_CLOEXEC);
        if (c < 0) break;
        atomic_fetch_add(&s->accepts, 1);
        char req[2048];
        while (read_http_req_head(c, req, sizeof req) > 0) {
            int idx = atomic_fetch_add(&s->requests, 1) + 1;
            assert(strcasestr(req, "Connection: keep-alive") != NULL);
            if (idx == 1) {
                const char* resp =
                    "HTTP/1.1 200 OK\r\n"
                    "Content-Length: 5\r\n"
                    "Connection: keep-alive\r\n"
                    "\r\n"
                    "hello";
                assert(send(c, resp, strlen(resp), MSG_NOSIGNAL) == (ssize_t)strlen(resp));
            } else {
                const char* resp =
                    "HTTP/1.1 200 OK\r\n"
                    "Transfer-Encoding: chunked\r\n"
                    "Connection: keep-alive\r\n"
                    "\r\n"
                    "5\r\nworld\r\n0\r\n\r\n";
                assert(send(c, resp, strlen(resp), MSG_NOSIGNAL) == (ssize_t)strlen(resp));
            }
            if (idx >= 2) break;
        }
        close(c);
        if (atomic_load(&s->requests) >= 2) break;
    }
    return NULL;
}

static void test_http_keepalive(void) {
    unsetenv("D1_NET_CONTAINED");
    unsetenv("D1_NET_CONTAINED_IP");
    unsetenv("D1_NET_LOW_PORT_OFFSET");

    int lfd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    assert(lfd >= 0);
    struct sockaddr_in sa = {.sin_family = AF_INET, .sin_port = 0};
    inet_pton(AF_INET, "127.0.0.1", &sa.sin_addr);
    assert(bind(lfd, (struct sockaddr*)&sa, sizeof sa) == 0);
    socklen_t sl = sizeof sa;
    assert(getsockname(lfd, (struct sockaddr*)&sa, &sl) == 0);
    u16 port = ntohs(sa.sin_port);
    assert(listen(lfd, 4) == 0);

    HttpSrv srv = {.listen_fd = lfd};
    pthread_t th;
    assert(pthread_create(&th, NULL, http_keepalive_server, &srv) == 0);

    char base[128], u1[160], u2[160];
    snprintf(base, sizeof base, "http://127.0.0.1:%u", port);
    snprintf(u1, sizeof u1, "http://127.0.0.1:%u/one", port);
    snprintf(u2, sizeof u2, "http://127.0.0.1:%u/two", port);

    s32 tmpl = sceHttpCreateTemplate(1, "d1test", 2, 0);
    assert(tmpl > 0);
    s32 conn = sceHttpCreateConnectionWithURL(tmpl, base, 1 /* keepalive */);
    assert(conn > 0);

    // Request 1 (Content-Length)
    s32 r1 = sceHttpCreateRequestWithURL(conn, 0, u1, 0);
    assert(r1 > 0);
    assert(sceHttpSendRequest(r1, NULL, 0) == 0);
    s32 code = 0;
    assert(sceHttpGetStatusCode(r1, &code) == 0 && code == 200);
    u8 body[32] = {0};
    assert(sceHttpReadData(r1, body, sizeof body) == 5);
    assert(memcmp(body, "hello", 5) == 0);
    assert(sceHttpDeleteRequest(r1) == 0);

    // Request 2 (chunked, reusing the same underlying TCP connection)
    s32 r2 = sceHttpCreateRequestWithURL(conn, 0, u2, 0);
    assert(r2 > 0);
    assert(sceHttpSendRequest(r2, NULL, 0) == 0);
    code = 0;
    assert(sceHttpGetStatusCode(r2, &code) == 0 && code == 200);
    memset(body, 0, sizeof body);
    s32 got = 0, n;
    while ((n = sceHttpReadData(r2, body + got, sizeof body - (size_t)got)) > 0) got += n;
    assert(got == 5 && memcmp(body, "world", 5) == 0);
    assert(sceHttpDeleteRequest(r2) == 0);

    assert(sceHttpDeleteConnection(conn) == 0);
    assert(sceHttpDeleteTemplate(tmpl) == 0);

    assert(pthread_join(th, NULL) == 0);
    close(lfd);
    assert(atomic_load(&srv.requests) == 2);
    assert(atomic_load(&srv.accepts) == 1); // proved 1 TCP connection served both requests
}

int main(void) {
    alarm(15);
    test_contained_resolver();
    test_low_port_offset_and_refuse();
    test_epoll_o1_and_us_timeout();
    test_http_keepalive();
    puts("net_contained_test: PASS");
    return 0;
}
