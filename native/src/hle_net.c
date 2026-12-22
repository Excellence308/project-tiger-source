// SPDX-License-Identifier: GPL-2.0-or-later
// d1native: networking. Real Linux sockets behind libSceNet, a connected network for libSceNetCtl,
// a signed-in user for libSceNpManager, and an HTTP/1.1 client (TLS through the system OpenSSL,
// loaded at runtime) behind libSceHttp.
//
// Names resolve through the system resolver, so the Project Tiger "lab network" (d1-linux.sh
// net-up: 10.77.0.2 on lo plus /etc/hosts redirects) sends the original servers' host names to the This PC
// servers. D1_GUEST_IP is the address the game is told it has (default 10.77.0.2).
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <time.h>
#include <unistd.h>

#include "d1.h"

#ifdef _WIN32
#define D1_OSFD(f) ((int)d1n_native(f))  // OpenSSL wants the SOCKET
#else
#define D1_OSFD(f) (f)
#endif

static const char* guest_ip_env(void) {
    const char* ip = getenv("D1_GUEST_IP");
    return ip && *ip ? ip : "10.77.0.2";
}

// ---- Play together: this game's own address among the players -----------------------------------------------
// With D1_NET_SELF=10.78.0.N (d1-linux.sh sets it from the relay's "peer address" line in a together session) the
// game is player N: it is told 10.78.0.N is its address, and every other 10.78.x.y is another player's game. On
// the host those are 127.78.x.y (D1_NET_PEER_NET moves them), where the relay stands in for the players on other
// PCs; the game's own sockets bind 127.78.0.N, the only source the relay accepts from it.
#define PEER_GUEST_NET 0x0A4E0000u // 10.78.0.0/16
static u32 g_self, g_peer_host = 0x7F4E0000u; // host byte order
static pthread_once_t self_once = PTHREAD_ONCE_INIT;
static char g_self_text[16];
static void self_init(void) {
    const char* e = getenv("D1_NET_SELF");
    if (!e || !*e) return;
    struct in_addr a;
    if (inet_pton(AF_INET, e, &a) != 1 || (ntohl(a.s_addr) & 0xFFFF0000u) != PEER_GUEST_NET || !(ntohl(a.s_addr) & 0xFFFF)) {
        d1_log("[net] D1_NET_SELF=%s is not an address in 10.78.0.0/16: playing on our own", e);
        return;
    }
    const char* pn = getenv("D1_NET_PEER_NET");
    unsigned b;
    if (pn && sscanf(pn, "127.%u", &b) == 1 && b < 256) g_peer_host = 0x7F000000u | (b << 16);
    g_self = ntohl(a.s_addr);
    snprintf(g_self_text, sizeof g_self_text, "%s", e);
    struct in_addr h = {.s_addr = htonl(g_peer_host | (g_self & 0xFFFF))};
    char hs[16];
    inet_ntop(AF_INET, &h, hs, sizeof hs);
    d1_log("[net] Play together: this game is %s among the players (%s on this PC)", e, hs);
}
u32 d1_net_self(void) {
    pthread_once(&self_once, self_init);
    return g_self;
}
// the address the game is told it has: D1_NET_SELF in a together session, else the lab address
static const char* guest_ip(void) { return d1_net_self() ? g_self_text : guest_ip_env(); }
static u32 self_host(void) { return g_peer_host | (g_self & 0xFFFF); }
// sockets bound to "any" (shown back as 0.0.0.0)
static unsigned char bound_any[4096];

// ==========================================================================================
// libSceNet errors: functions return 0x80410100 | errno and set the per-thread net errno
static __thread int net_errno;
static s32 net_fail(int linux_errno) {
    int e = d1_errno_to_bsd(linux_errno);
    if (linux_errno == EINPROGRESS) e = 36;
    if (linux_errno == ECONNREFUSED) e = 61;
    if (linux_errno == ECONNRESET) e = 54;
    if (linux_errno == ENOTCONN) e = 57;
    if (linux_errno == EADDRINUSE) e = 48;
    if (linux_errno == EADDRNOTAVAIL) e = 49;
    if (linux_errno == ENETUNREACH) e = 51;
    if (linux_errno == EHOSTUNREACH) e = 65;
    if (linux_errno == EISCONN) e = 56;
    if (linux_errno == EALREADY) e = 37;
    if (linux_errno == EMSGSIZE) e = 40;
    net_errno = e;
    return (s32)(0x80410100u | (u32)e);
}
HLE(libSceNet)
int* sceNetErrnoLoc(void) { return &net_errno; }

HLE(libSceNet)
s32 sceNetInit(void) {
    TRACE();
#ifdef _WIN32
    d1n_init();
#endif
    return 0;
}
HLE(libSceNet)
s32 sceNetTerm(void) { return 0; }
static atomic_int next_pool = 1;
HLE(libSceNet)
s32 sceNetPoolCreate(const char* name, s32 size, s32 flags) { return atomic_fetch_add(&next_pool, 1); }
HLE(libSceNet)
s32 sceNetPoolDestroy(s32 id) { return 0; }
HLE(libSceNet)
s32 sceNetGetMacAddress(u8* mac, s32 flags) {
    static const u8 m[6] = {0x02, 0xd1, 0x4e, 0x41, 0x54, 0x01};
    memcpy(mac, m, 6);
    return 0;
}
HLE(libSceNet)
u16 sceNetHtons(u16 v) { return htons(v); }
HLE(libSceNet)
u16 sceNetNtohs(u16 v) { return ntohs(v); }
HLE(libSceNet)
s32 sceNetInetPton(s32 af, const char* src, void* dst) {
    int r = inet_pton(af == 28 ? AF_INET6 : AF_INET, src, dst);
    return r == 1 ? 1 : 0;
}
HLE(libSceNet)
const char* sceNetInetNtop(s32 af, const void* src, char* dst, u32 size) {
    return inet_ntop(af == 28 ? AF_INET6 : AF_INET, src, dst, size);
}

#ifdef _WIN32
// the lab address the game is told it has is not on this PC: with D1_NET_REDIRECT (127.77.0.2, where the relay
// listens) the game's 10.77.0.2 means that address, and back
static void lab_swap(struct in_addr* a, int to_guest) {
    const char* rd = getenv("D1_NET_REDIRECT");
    struct in_addr lab, host;
    if (!rd || !*rd || inet_pton(AF_INET, guest_ip_env(), &lab) != 1 || inet_pton(AF_INET, rd, &host) != 1) return;
    if (!to_guest && a->s_addr == lab.s_addr) *a = host;
    else if (to_guest && a->s_addr == host.s_addr) *a = lab;
}
#endif
// BSD sockaddr_in: u8 len, u8 family, u16 port, u32 addr, u16 vport, char zero[6]
static socklen_t to_host_addr(const u8* g, struct sockaddr_in* h) {
    memset(h, 0, sizeof *h);
    h->sin_family = AF_INET;
    if (!g) return sizeof *h;
    memcpy(&h->sin_port, g + 2, 2);
    memcpy(&h->sin_addr, g + 4, 4);
    // the game's idea of its own address is the lab address; on the host that is a real alias
#ifdef _WIN32
    lab_swap(&h->sin_addr, 0);
#endif
    u32 ip = ntohl(h->sin_addr.s_addr);
    if (d1_net_self() && (ip & 0xFFFF0000u) == PEER_GUEST_NET) // another player (or this game): the relay's loopback
        h->sin_addr.s_addr = htonl(g_peer_host | (ip & 0xFFFF));
    return sizeof *h;
}
#ifdef _WIN32
// Contained (D1_NET_REDIRECT set, the launcher's native option): the game reaches the relay on loopback and nothing else, so a numeric
// address that is not on this PC is refused as the emulator's contained network does (names already all resolve to the relay).
static int contained_refuses(const struct sockaddr_in* h) {
    const char* rd = getenv("D1_NET_REDIRECT");
    return rd && *rd && (ntohl(h->sin_addr.s_addr) >> 24) != 127;
}
#else
#define contained_refuses(h) 0
#endif
static void to_guest_addr(const struct sockaddr_in* h, u8* g, u32* glen) {
    if (!g) return;
    u8 tmp[16] = {16, 2};
    memcpy(tmp + 2, &h->sin_port, 2);
    u32 ip = ntohl(h->sin_addr.s_addr);
    if (d1_net_self() && (ip & 0xFFFF0000u) == g_peer_host) ip = PEER_GUEST_NET | (ip & 0xFFFF);
    u32 nip = htonl(ip);
#ifdef _WIN32
    lab_swap((struct in_addr*)&nip, 1);
#endif
    memcpy(tmp + 4, &nip, 4);
    u32 n = glen && *glen < 16 ? *glen : 16;
    memcpy(g, tmp, n);
    if (glen) *glen = 16;
}
static int map_msg_flags(int f) {
    int r = MSG_NOSIGNAL;
    if (f & 0x2) r |= MSG_PEEK;
    if (f & 0x40) r |= MSG_WAITALL;
    if (f & 0x80) r |= MSG_DONTWAIT;
    return r;
}

static atomic_int sock_log_budget = 40;
HLE(libSceNet)
s32 sceNetSocket(const char* name, s32 family, s32 type, s32 proto) {
    int t;
    switch (type) {
    case 1: case 10: t = SOCK_STREAM; break;
    case 2: case 6: t = SOCK_DGRAM; break;
    default:
        d1_log("[net] socket type %d refused", type);
        return net_fail(EPROTONOSUPPORT);
    }
    int fd = socket(AF_INET, t | SOCK_CLOEXEC, 0);
    if (fd < 0) return net_fail(errno);
    if (atomic_fetch_sub(&sock_log_budget, 1) > 0)
        d1_log("[net] socket \"%s\" (%s%s) -> %d", name ? name : "", t == SOCK_STREAM ? "tcp" : "udp",
               type >= 6 ? ", p2p" : "", fd);
    return fd;
}
HLE(libSceNet)
s32 sceNetSocketClose(s32 s) {
    if (s >= 0 && s < (int)sizeof bound_any) bound_any[s] = 0;
    return close(s) ? net_fail(errno) : 0;
}
HLE(libSceNet)
s32 sceNetBind(s32 s, const u8* addr, u32 len) {
    struct sockaddr_in h;
    to_host_addr(addr, &h);
    if (d1_net_self()) { // the game's own address, any, or the lab address: its player address on this PC
        u32 ip = ntohl(h.sin_addr.s_addr), lab = 0;
        inet_pton(AF_INET, guest_ip_env(), &lab);
        if (ip == 0 || ip == self_host() || h.sin_addr.s_addr == lab) {
            if (s >= 0 && s < (int)sizeof bound_any) bound_any[s] = ip == 0;
            h.sin_addr.s_addr = htonl(self_host());
        }
    }
    if (bind(s, (struct sockaddr*)&h, sizeof h)) {
        int e = errno;
        char ip[32];
        inet_ntop(AF_INET, &h.sin_addr, ip, sizeof ip);
        d1_log("[net] bind %s:%u failed: %s", ip, ntohs(h.sin_port), strerror(e));
        return net_fail(e);
    }
    return 0;
}
HLE(libSceNet)
s32 sceNetListen(s32 s, s32 backlog) { return listen(s, backlog) ? net_fail(errno) : 0; }
HLE(libSceNet)
s32 sceNetConnect(s32 s, const u8* addr, u32 len) {
    struct sockaddr_in h;
    to_host_addr(addr, &h);
    if (contained_refuses(&h)) return net_fail(ECONNREFUSED);
    char ip[32];
    inet_ntop(AF_INET, &h.sin_addr, ip, sizeof ip);
    int r = connect(s, (struct sockaddr*)&h, sizeof h);
    if (r && errno != EINPROGRESS) d1_log("[net] connect %s:%u failed: %s", ip, ntohs(h.sin_port), strerror(errno));
    else d1_log("[net] connect %s:%u%s", ip, ntohs(h.sin_port), r ? " (in progress)" : "");
    return r ? net_fail(errno) : 0;
}
HLE(libSceNet)
s32 sceNetAccept(s32 s, u8* addr, u32* len) {
    struct sockaddr_in h;
    socklen_t hl = sizeof h;
    int fd = accept4(s, (struct sockaddr*)&h, &hl, SOCK_CLOEXEC);
    if (fd < 0) return net_fail(errno);
    to_guest_addr(&h, addr, len);
    return fd;
}
HLE(libSceNet)
s32 sceNetSend(s32 s, const void* buf, u64 n, s32 flags) {
    ssize_t r = send(s, buf, n, map_msg_flags(flags));
    return r < 0 ? net_fail(errno) : (s32)r;
}
HLE(libSceNet)
s32 sceNetRecv(s32 s, void* buf, u64 n, s32 flags) {
    ssize_t r = recv(s, buf, n, map_msg_flags(flags) & ~MSG_NOSIGNAL);
    return r < 0 ? net_fail(errno) : (s32)r;
}
HLE(libSceNet)
s32 sceNetSendto(s32 s, const void* buf, u64 n, s32 flags, const u8* addr, u32 alen) {
    struct sockaddr_in h;
    ssize_t r;
    if (addr) {
        to_host_addr(addr, &h);
        if (contained_refuses(&h)) return net_fail(ECONNREFUSED);
        r = sendto(s, buf, n, map_msg_flags(flags), (struct sockaddr*)&h, sizeof h);
    } else {
        r = send(s, buf, n, map_msg_flags(flags));
    }
    return r < 0 ? net_fail(errno) : (s32)r;
}
HLE(libSceNet)
s32 sceNetRecvfrom(s32 s, void* buf, u64 n, s32 flags, u8* addr, u32* alen) {
    struct sockaddr_in h;
    socklen_t hl = sizeof h;
    ssize_t r = recvfrom(s, buf, n, map_msg_flags(flags) & ~MSG_NOSIGNAL, (struct sockaddr*)&h, &hl);
    if (r < 0) return net_fail(errno);
    to_guest_addr(&h, addr, alen);
    return (s32)r;
}
typedef struct { void* name; u32 namelen; struct { void* base; u64 len; }* iov; s32 iovlen;
                 void* control; u32 controllen; s32 flags; } GMsghdr;
HLE(libSceNet)
s32 sceNetSendmsg(s32 s, const GMsghdr* m, s32 flags) {
    struct sockaddr_in h;
    struct msghdr hm = {0};
    if (m->name) { to_host_addr(m->name, &h); if (contained_refuses(&h)) return net_fail(ECONNREFUSED); hm.msg_name = &h; hm.msg_namelen = sizeof h; }
    hm.msg_iov = (struct iovec*)m->iov; // same layout: pointer + 64-bit length
    hm.msg_iovlen = m->iovlen;
    ssize_t r = sendmsg(s, &hm, map_msg_flags(flags));
    return r < 0 ? net_fail(errno) : (s32)r;
}

// socket options (level 0xffff = SOL_SOCKET)
HLE(libSceNet)
s32 sceNetSetsockopt(s32 s, s32 level, s32 opt, const void* val, u32 len) {
    int iv = val && len >= 4 ? *(const int*)val : 0;
    if (level == 0xffff) {
        switch (opt) {
        case 0x1200: { // SO_NBIO
#ifdef _WIN32
            d1n_nonblock(s, iv != 0);
#else
            int fl = fcntl(s, F_GETFL);
            fcntl(s, F_SETFL, iv ? fl | O_NONBLOCK : fl & ~O_NONBLOCK);
#endif
            return 0;
        }
        case 0x1105: case 0x1106: { // SO_SNDTIMEO / SO_RCVTIMEO, in microseconds
            struct timeval tv = {iv / 1000000, iv % 1000000};
            setsockopt(s, SOL_SOCKET, opt == 0x1105 ? SO_SNDTIMEO : SO_RCVTIMEO, &tv, sizeof tv);
            return 0;
        }
        case 0x4: setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &iv, 4); return 0;
        case 0x200: setsockopt(s, SOL_SOCKET, SO_REUSEPORT, &iv, 4); return 0;
        case 0x8: setsockopt(s, SOL_SOCKET, SO_KEEPALIVE, &iv, 4); return 0;
        case 0x20: setsockopt(s, SOL_SOCKET, SO_BROADCAST, &iv, 4); return 0;
        case 0x1001: setsockopt(s, SOL_SOCKET, SO_SNDBUF, &iv, 4); return 0;
        case 0x1002: setsockopt(s, SOL_SOCKET, SO_RCVBUF, &iv, 4); return 0;
        case 0x80: setsockopt(s, SOL_SOCKET, SO_LINGER, val, 8); return 0;
        default: return 0; // PS4-only options (crypto, policy, priority, name...): accepted
        }
    }
    if (level == 6 && opt == 1) { setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &iv, 4); return 0; }
    if (level == 0) { // IP options
        if (opt == 3) setsockopt(s, IPPROTO_IP, IP_TOS, &iv, 4);
        if (opt == 4) setsockopt(s, IPPROTO_IP, IP_TTL, &iv, 4);
        return 0;
    }
    return 0;
}
HLE(libSceNet)
s32 sceNetGetsockopt(s32 s, s32 level, s32 opt, void* val, u32* len) {
    int iv = 0;
    socklen_t l = 4;
    if (level == 0xffff) {
        switch (opt) {
        case 0x1007: getsockopt(s, SOL_SOCKET, SO_ERROR, &iv, &l); iv = d1_errno_to_bsd(iv); break;
        case 0x1008: getsockopt(s, SOL_SOCKET, SO_TYPE, &iv, &l); break;
        case 0x1001: getsockopt(s, SOL_SOCKET, SO_SNDBUF, &iv, &l); break;
        case 0x1002: getsockopt(s, SOL_SOCKET, SO_RCVBUF, &iv, &l); break;
#ifdef _WIN32
        case 0x1200: iv = d1n_nonblock(s, -1); break;
#else
        case 0x1200: iv = (fcntl(s, F_GETFL) & O_NONBLOCK) != 0; break;
#endif
        default: break;
        }
    }
    if (val && len && *len >= 4) { *(int*)val = iv; *len = 4; }
    return 0;
}
HLE(libSceNet)
s32 sceNetGetSockInfo(s32 s, void* info, s32 n, s32 flags) {
    if (info && n > 0) memset(info, 0, 0x60 * (size_t)n);
    return 0;
}

// epoll: we keep the guest's data word per (epoll, socket)
#define MAX_EP_ITEMS 4096
static struct { int ep, fd; u64 data; } ep_items[MAX_EP_ITEMS];
static pthread_mutex_t ep_lock = PTHREAD_MUTEX_INITIALIZER;
static u32 ep_to_host(u32 e) {
    u32 r = 0;
    if (e & 1) r |= EPOLLIN;
    if (e & 2) r |= EPOLLOUT;
    if (e & 8) r |= EPOLLERR;
    if (e & 0x10) r |= EPOLLHUP;
    return r;
}
static u32 ep_to_guest(u32 e) {
    u32 r = 0;
    if (e & EPOLLIN) r |= 1;
    if (e & EPOLLOUT) r |= 2;
    if (e & EPOLLERR) r |= 8;
    if (e & (EPOLLHUP | EPOLLRDHUP)) r |= 0x10;
    return r;
}
typedef struct { u32 events, pad; u64 ident; u64 data; } GEpollEvent;
HLE(libSceNet)
s32 sceNetEpollCreate(const char* name, s32 flags) {
    int ep = epoll_create1(EPOLL_CLOEXEC);
    return ep < 0 ? net_fail(errno) : ep;
}
HLE(libSceNet)
s32 sceNetEpollDestroy(s32 ep) { close(ep); return 0; }
HLE(libSceNet)
s32 sceNetEpollControl(s32 ep, s32 op, s32 id, GEpollEvent* ev) {
    struct epoll_event he = {0};
    he.data.fd = id;
    if (ev) he.events = ep_to_host(ev->events);
    int hop = op == 1 ? EPOLL_CTL_ADD : op == 2 ? EPOLL_CTL_MOD : EPOLL_CTL_DEL;
    if (epoll_ctl(ep, hop, id, &he)) return net_fail(errno);
    pthread_mutex_lock(&ep_lock);
    int slot = -1;
    for (int i = 0; i < MAX_EP_ITEMS; i++) {
        if (ep_items[i].ep == ep && ep_items[i].fd == id && ep_items[i].ep) { slot = i; break; }
        if (slot < 0 && !ep_items[i].ep) slot = i;
    }
    if (slot >= 0) {
        if (hop == EPOLL_CTL_DEL) ep_items[slot].ep = 0;
        else { ep_items[slot].ep = ep; ep_items[slot].fd = id; ep_items[slot].data = ev ? ev->data : 0; }
    }
    pthread_mutex_unlock(&ep_lock);
    return 0;
}
HLE(libSceNet)
s32 sceNetEpollWait(s32 ep, GEpollEvent* out, s32 max, s32 timeout_us) {
    struct epoll_event he[64];
    if (max > 64) max = 64;
    int ms = timeout_us < 0 ? -1 : (timeout_us + 999) / 1000;
    int n = epoll_wait(ep, he, max, ms);
    if (n < 0) return errno == EINTR ? 0 : net_fail(errno);
    pthread_mutex_lock(&ep_lock);
    for (int i = 0; i < n; i++) {
        out[i].events = ep_to_guest(he[i].events);
        out[i].pad = 0;
        out[i].ident = (u64)he[i].data.fd;
        out[i].data = 0;
        for (int k = 0; k < MAX_EP_ITEMS; k++)
            if (ep_items[k].ep == ep && ep_items[k].fd == he[i].data.fd) { out[i].data = ep_items[k].data; break; }
    }
    pthread_mutex_unlock(&ep_lock);
    return n;
}

// resolver (system resolver: /etc/hosts first, which is where the lab redirects live)
static atomic_int next_resolver = 1;
HLE(libSceNet)
s32 sceNetResolverCreate(const char* name, s32 pool, s32 flags) { return atomic_fetch_add(&next_resolver, 1); }
HLE(libSceNet)
s32 sceNetResolverDestroy(s32 id) { return 0; }
HLE(libSceNet)
s32 sceNetResolverAbort(s32 id, s32 flags) { return 0; }

static int resolve4(const char* host, struct in_addr* out) {
#ifdef _WIN32
    // no hosts-file redirects without admin rights: D1_NET_REDIRECT (the relay's lab address, 127.77.0.2) answers
    // every name but the numeric ones and localhost, so the original servers' names reach our servers only
    const char* rd = getenv("D1_NET_REDIRECT");
    d1n_init();
    if (rd && *rd && strcmp(host, "localhost") && inet_pton(AF_INET, host, out) != 1) return inet_pton(AF_INET, rd, out) == 1 ? 0 : -1;
#endif
    if (inet_pton(AF_INET, host, out) == 1) return 0;
    struct addrinfo hints = {0}, *res = NULL;
    hints.ai_family = AF_INET;
    int r = getaddrinfo(host, NULL, &hints, &res);
    if (r || !res) return -1;
    *out = ((struct sockaddr_in*)res->ai_addr)->sin_addr;
    freeaddrinfo(res);
    return 0;
}
HLE(libSceNet)
s32 sceNetResolverStartNtoa(s32 id, const char* host, u32* addr, s32 timeout, s32 retry, s32 flags) {
    struct in_addr a;
    if (resolve4(host, &a)) {
        d1_log("[net] resolve %s: not found (is the lab network up? d1-linux.sh net-up)", host);
        return net_fail(EHOSTUNREACH);
    }
    char ip[32];
    inet_ntop(AF_INET, &a, ip, sizeof ip);
    d1_log("[net] resolve %s -> %s", host, ip);
    *addr = a.s_addr;
    return 0;
}

// ==========================================================================================
// libSceNetCtl: the network is up, with the lab address
#define MAX_NETCTL_CB 8
typedef void (PS4_SYSV_ABI *NetCtlCb)(int, void*); // the game's own code: System V calls
static struct { NetCtlCb fn; void* arg; int fired; } netctl_cb[MAX_NETCTL_CB];
HLE(libSceNetCtl)
s32 sceNetCtlInit(void) { TRACE(); return 0; }
HLE(libSceNetCtl)
void sceNetCtlTerm(void) {}
HLE(libSceNetCtl)
s32 sceNetCtlGetState(s32* state) { *state = 3; return 0; } // IPOBTAINED
HLE(libSceNetCtl)
s32 sceNetCtlGetResult(s32 event, s32* err) { if (err) *err = 0; return 0; }
HLE(libSceNetCtl)
s32 sceNetCtlRegisterCallback(NetCtlCb fn, void* arg, s32* cid) {
    for (int i = 0; i < MAX_NETCTL_CB; i++)
        if (!netctl_cb[i].fn) {
            netctl_cb[i].fn = fn; netctl_cb[i].arg = arg; netctl_cb[i].fired = 0;
            if (cid) *cid = i;
            return 0;
        }
    return (s32)0x80412104; // CALLBACK_MAX
}
HLE(libSceNetCtl)
s32 sceNetCtlUnregisterCallback(s32 cid) {
    if (cid >= 0 && cid < MAX_NETCTL_CB) netctl_cb[cid].fn = NULL;
    return 0;
}
HLE(libSceNetCtl)
s32 sceNetCtlCheckCallback(void) {
    for (int i = 0; i < MAX_NETCTL_CB; i++)
        if (netctl_cb[i].fn && !netctl_cb[i].fired) {
            netctl_cb[i].fired = 1;
            d1_log("[netctl] telling the game the network is up (%s)", guest_ip());
            netctl_cb[i].fn(3, netctl_cb[i].arg); // IPOBTAINED
        }
    return 0;
}
HLE(libSceNetCtl)
s32 sceNetCtlGetInfo(s32 code, u8* info) {
    switch (code) {
    case 1: *(u32*)info = 0; break;                                  // device: wired
    case 2: sceNetGetMacAddress(info, 0); break;                     // MAC
    case 3: *(u32*)info = 1500; break;                               // MTU
    case 4: *(u32*)info = 1; break;                                  // link up
    case 11: *(u32*)info = 0; break;                                 // ip config: DHCP
    case 12: strcpy((char*)info, "d1native"); break;                 // DHCP host name
    case 14: snprintf((char*)info, 16, "%s", guest_ip()); break;     // IP address
    case 15: strcpy((char*)info, "255.255.255.0"); break;            // netmask
    case 16: case 17: snprintf((char*)info, 16, "%s", guest_ip()); break; // route, DNS
    case 18: strcpy((char*)info, "0.0.0.0"); break;
    case 19: *(u32*)info = 0; break;                                 // no proxy
    default: memset(info, 0, 4); break;
    }
    return 0;
}
HLE(libSceNetCtl)
s32 sceNetCtlGetNatInfo(u32* nat) {
    // { u32 size; s32 stun_status; s32 nat_type; u32 mapped_addr }
    nat[1] = 1;  // STUN ok
    nat[2] = 2;  // NAT type 2
    struct in_addr a;
    inet_pton(AF_INET, guest_ip(), &a);
    nat[3] = a.s_addr;
    return 0;
}

// ==========================================================================================
// libSceNpManager: signed in, PSN available. (Auth codes and matchmaking need the shadNet
// server and come in the next step.)
#define NP_SIGNED_IN 2
static struct { void* fn; void* arg; int fired; } np_state_cb;
static int np_req_result[256];
static atomic_int next_np_req = 1;

HLE(libSceNpManager)
s32 sceNpGetState(s32 user, s32* state) { *state = NP_SIGNED_IN; return 0; }
HLE(libSceNpManager)
s32 sceNpRegisterStateCallback(void* fn, void* arg) {
    // 0 is success: the game's NP toolkit (its "Toolkit::NP" thread) treats anything else as a failure and stops
    // setting itself up, so the roster's friend list, presence and the web API push events never started
    np_state_cb.fn = fn; np_state_cb.arg = arg; np_state_cb.fired = 0;
    d1_log("[np] state callback registered");
    return 0;
}
HLE(libSceNpManager)
s32 sceNpUnregisterStateCallback(s32 id) { np_state_cb.fn = NULL; return 0; }
static void drain_pushes(void);
HLE(libSceNpManager)
s32 sceNpCheckCallback(void) {
    drain_pushes();
    if (np_state_cb.fn && !np_state_cb.fired) {
        np_state_cb.fired = 1;
        u8 npid[36] = {0};
        snprintf((char*)npid, 17, "%s", d1_user_name());
        d1_log("[np] telling the game user 1 is signed in to PSN (Guardian name from %s)", getenv("D1_USER_NAME_FROM") ? getenv("D1_USER_NAME_FROM") : "the default");
        ((void (PS4_SYSV_ABI *)(s32, s32, void*, void*))np_state_cb.fn)(1, NP_SIGNED_IN, npid, np_state_cb.arg);
    }
    return 0;
}
HLE(libSceNpManager)
s32 sceNpCreateAsyncRequest(const void* p) {
    int id = atomic_fetch_add(&next_np_req, 1);
    np_req_result[id & 255] = 0;
    return id;
}
HLE(libSceNpManager)
s32 sceNpCreateRequest(void) { return sceNpCreateAsyncRequest(NULL); }
HLE(libSceNpManager)
s32 sceNpDeleteRequest(s32 id) { return 0; }
HLE(libSceNpManager)
s32 sceNpAbortRequest(s32 id) { return 0; }
HLE(libSceNpManager)
s32 sceNpPollAsync(s32 id, s32* result) { if (result) *result = np_req_result[id & 255]; return 0; } // finished
HLE(libSceNpManager)
s32 sceNpCheckNpAvailability(s32 id, const void* online_id) {
    d1_log("[np] PSN availability check: available");
    np_req_result[id & 255] = 0;
    return 0;
}
HLE(libSceNpManager)
s32 sceNpCheckPlus(s32 id, const void* param, u8* result) {
    if (result) { memset(result, 0, 33); result[0] = 1; } // PS Plus: yes
    np_req_result[id & 255] = 0;
    return 0;
}
HLE(libSceNpManager)
s32 sceNpGetAccountCountry(const void* online_id, char* cc) { cc[0] = 'u'; cc[1] = 's'; cc[2] = 0; cc[3] = 0; return 0; }
HLE(libSceNpManager)
s32 sceNpGetParentalControlInfo(s32 id, const void* online_id, s8* age, u8* info) {
    if (age) *age = 30;
    if (info) memset(info, 0, 3);
    return 0;
}
HLE(libSceNpManager)
s32 sceNpGetGamePresenceStatus(const void* online_id, s32* st) { *st = 1; return 0; } // online
HLE(libSceNpManager)
s32 sceNpNotifyPlusFeature(const void* p) { return 0; }

// ==========================================================================================
// TLS through the system OpenSSL (libssl.so.3), loaded on first use. Certificates are not
// checked: the This PC responder uses a certificate made at each start.
static void* ssl_lib;
static void* ssl_ctx;
static int (*p_OPENSSL_init_ssl)(u64, const void*);
static const void* (*p_TLS_client_method)(void);
static void* (*p_SSL_CTX_new)(const void*);
static void (*p_SSL_CTX_set_verify)(void*, int, void*);
static void* (*p_SSL_new)(void*);
static int (*p_SSL_set_fd)(void*, int);
static long (*p_SSL_ctrl)(void*, int, long, void*);
static int (*p_SSL_connect)(void*);
static int (*p_SSL_read)(void*, void*, int);
static int (*p_SSL_write)(void*, const void*, int);
static int (*p_SSL_shutdown)(void*);
static void (*p_SSL_free)(void*);
static int (*p_SSL_get_error)(const void*, int);
static pthread_mutex_t ssl_lock = PTHREAD_MUTEX_INITIALIZER;

static int ssl_init(void) {
    pthread_mutex_lock(&ssl_lock);
    if (!ssl_ctx) {
        const char* names[] = {"libssl.so.3", "libssl.so", NULL};
        for (int i = 0; names[i] && !ssl_lib; i++) ssl_lib = dlopen(names[i], RTLD_NOW);
        if (ssl_lib) {
#define S(n) p_##n = dlsym(ssl_lib, #n)
            S(OPENSSL_init_ssl); S(TLS_client_method); S(SSL_CTX_new); S(SSL_CTX_set_verify); S(SSL_new);
            S(SSL_set_fd); S(SSL_ctrl); S(SSL_connect); S(SSL_read); S(SSL_write); S(SSL_shutdown);
            S(SSL_free); S(SSL_get_error);
#undef S
            if (p_OPENSSL_init_ssl && p_SSL_CTX_new && p_SSL_connect && p_SSL_get_error) {
                p_OPENSSL_init_ssl(0, NULL);
                ssl_ctx = p_SSL_CTX_new(p_TLS_client_method());
                if (ssl_ctx) p_SSL_CTX_set_verify(ssl_ctx, 0 /*SSL_VERIFY_NONE*/, NULL);
            }
        }
        if (!ssl_ctx) d1_log("[http] OpenSSL (libssl.so.3) not usable: https requests will fail");
    }
    pthread_mutex_unlock(&ssl_lock);
    return ssl_ctx ? 0 : -1;
}

// ==========================================================================================
// libSceHttp: templates, connections and requests share one id space
#define MAX_HTTP 512
#define MAX_HDR 32
typedef struct { char* name; char* value; } Hdr;
typedef struct {
    int kind; // 1 template, 2 connection, 3 request
    int parent;
    char ua[128];
    Hdr hdr[MAX_HDR];
    int nhdr;
    // connection
    char scheme[8], host[256];
    u16 port;
    // request
    char method[16], path[2048];
    u64 content_length;
    int chunked_send;
    // response
    int fd;
    void* ssl;
    int status;
    int has_len;
    u64 resp_len, resp_read;
    int resp_chunked, eof;
    u64 chunk_left;
    s32 read_error; // sticky; deliver bytes already copied before reporting failure
    u8* buf;
    size_t buf_len, buf_pos;
    u32 connect_timeout_us;
    Hdr rhdr[MAX_HDR];
    int nrhdr;
} HttpObj;
static HttpObj* http[MAX_HTTP];
static pthread_mutex_t http_lock = PTHREAD_MUTEX_INITIALIZER;

static int http_new(int kind, int parent) {
    pthread_mutex_lock(&http_lock);
    int id = 0;
    for (int i = 1; i < MAX_HTTP; i++)
        if (!http[i]) { id = i; break; }
    if (id) {
        http[id] = calloc(1, sizeof(HttpObj));
        http[id]->kind = kind;
        http[id]->parent = parent;
        http[id]->fd = -1;
        if (parent && http[parent]) {
            HttpObj* p = http[parent];
            snprintf(http[id]->ua, sizeof http[id]->ua, "%s", p->ua);
            snprintf(http[id]->scheme, 8, "%s", p->scheme);
            snprintf(http[id]->host, 256, "%s", p->host);
            http[id]->port = p->port;
            http[id]->connect_timeout_us = p->connect_timeout_us;
            for (int i = 0; i < p->nhdr; i++) {
                http[id]->hdr[i].name = strdup(p->hdr[i].name);
                http[id]->hdr[i].value = strdup(p->hdr[i].value);
            }
            http[id]->nhdr = p->nhdr;
        }
    }
    pthread_mutex_unlock(&http_lock);
    return id;
}
static HttpObj* http_get(int id) { return id > 0 && id < MAX_HTTP ? http[id] : NULL; }
static void http_close(HttpObj* o) {
    if (o->ssl) { p_SSL_shutdown(o->ssl); p_SSL_free(o->ssl); o->ssl = NULL; }
    if (o->fd >= 0) { close(o->fd); o->fd = -1; }
}
static void http_free(int id) {
    pthread_mutex_lock(&http_lock);
    HttpObj* o = http_get(id);
    if (o) {
        http_close(o);
        for (int i = 0; i < o->nhdr; i++) { free(o->hdr[i].name); free(o->hdr[i].value); }
        for (int i = 0; i < o->nrhdr; i++) { free(o->rhdr[i].name); free(o->rhdr[i].value); }
        free(o->buf);
        free(o);
        http[id] = NULL;
    }
    pthread_mutex_unlock(&http_lock);
}

#define HTTP_ERR_INVALID_ID ((s32)0x80431100)
#define HTTP_ERR_NETWORK ((s32)0x80431063)
#define HTTP_ERR_BAD_RESPONSE ((s32)0x80431064)
#define HTTP_ERR_BEFORE_SEND ((s32)0x80431065)
#define HTTP_ERR_NODNS ((s32)0x80436002)
#define HTTP_ERR_NO_CONTENT_LENGTH ((s32)0x80431071)
#define HTTP_ERR_INSUFFICIENT ((s32)0x80431076)
#define HTTP_ERR_INVALID_URL ((s32)0x80433060)

static int parse_url(const char* url, char* scheme, char* host, u16* port, char* path, size_t pathsz) {
    const char* p = strstr(url, "://");
    if (!p) return -1;
    snprintf(scheme, 8, "%.*s", (int)(p - url), url);
    for (char* c = scheme; *c; c++) *c = (char)tolower((unsigned char)*c);
    p += 3;
    const char* at = strpbrk(p, "@/");
    if (at && *at == '@') p = at + 1;
    const char* end = p + strcspn(p, "/?#");
    const char* colon = memchr(p, ':', end - p);
    if (colon) {
        snprintf(host, 256, "%.*s", (int)(colon - p), p);
        *port = (u16)atoi(colon + 1);
    } else {
        snprintf(host, 256, "%.*s", (int)(end - p), p);
        *port = !strcmp(scheme, "https") ? 443 : 80;
    }
    if (path) snprintf(path, pathsz, "%s", *end ? end : "/");
    return 0;
}

HLE(libSceHttp)
s32 sceHttpInit(s32 netpool, s32 sslctx, u64 pool) { TRACE(); return 1; }
HLE(libSceHttp)
s32 sceHttpTerm(s32 ctx) { return 0; }
HLE(libSceSsl)
s32 sceSslInit(u64 pool) { TRACE(); return 1; }
HLE(libSceSsl)
s32 sceSslTerm(s32 ctx) { return 0; }
HLE(libSceHttp)
s32 sceHttpsLoadCert(s32 ctx, s32 n, const void** ca, const void* cert, const void* key) { return 0; }
HLE(libSceHttp)
s32 sceHttpsSetSslCallback(s32 id, void* cb, void* arg) { return 0; }
HLE(libSceHttp)
s32 sceHttpCreateTemplate(s32 ctx, const char* ua, s32 ver, s32 proxy) {
    int id = http_new(1, 0);
    if (id) snprintf(http[id]->ua, sizeof http[id]->ua, "%s", ua ? ua : "");
    return id ? id : HTTP_ERR_INVALID_ID;
}
HLE(libSceHttp)
s32 sceHttpDeleteTemplate(s32 id) { http_free(id); return 0; }
HLE(libSceHttp)
s32 sceHttpSetConnectTimeOut(s32 id, u32 us) { HttpObj* o = http_get(id); if (o) o->connect_timeout_us = us; return 0; }
HLE(libSceHttp)
s32 sceHttpSetResolveRetry(s32 id, s32 n) { return 0; }
HLE(libSceHttp)
s32 sceHttpCreateConnectionWithURL(s32 tmpl, const char* url, s32 keepalive) {
    int id = http_new(2, tmpl);
    if (!id) return HTTP_ERR_INVALID_ID;
    if (parse_url(url, http[id]->scheme, http[id]->host, &http[id]->port, NULL, 0)) { http_free(id); return HTTP_ERR_INVALID_URL; }
    return id;
}
HLE(libSceHttp)
s32 sceHttpCreateConnection(s32 tmpl, const char* server, const char* scheme, u16 port, s32 keepalive) {
    int id = http_new(2, tmpl);
    if (!id) return HTTP_ERR_INVALID_ID;
    snprintf(http[id]->host, 256, "%s", server);
    snprintf(http[id]->scheme, 8, "%s", scheme ? scheme : "http");
    http[id]->port = port ? port : (!strcasecmp(http[id]->scheme, "https") ? 443 : 80);
    return id;
}
HLE(libSceHttp)
s32 sceHttpDeleteConnection(s32 id) { http_free(id); return 0; }

static const char* method_name(s32 m) {
    static const char* n[] = {"GET", "POST", "HEAD", "OPTIONS", "PUT", "DELETE", "TRACE", "CONNECT"};
    return m >= 0 && m < 8 ? n[m] : "GET";
}
HLE(libSceHttp)
s32 sceHttpCreateRequestWithURL(s32 conn, s32 method, const char* url, u64 len) {
    int id = http_new(3, conn);
    if (!id) return HTTP_ERR_INVALID_ID;
    HttpObj* o = http[id];
    snprintf(o->method, sizeof o->method, "%s", method_name(method));
    if (parse_url(url, o->scheme, o->host, &o->port, o->path, sizeof o->path)) { http_free(id); return HTTP_ERR_INVALID_URL; }
    o->content_length = len;
    return id;
}
HLE(libSceHttp)
s32 sceHttpCreateRequest2(s32 conn, const char* method, const char* path, u64 len) {
    int id = http_new(3, conn);
    if (!id) return HTTP_ERR_INVALID_ID;
    HttpObj* o = http[id];
    snprintf(o->method, sizeof o->method, "%s", method ? method : "GET");
    if (path && strstr(path, "://")) parse_url(path, o->scheme, o->host, &o->port, o->path, sizeof o->path);
    else snprintf(o->path, sizeof o->path, "%s", path && *path ? path : "/");
    o->content_length = len;
    return id;
}
HLE(libSceHttp)
s32 sceHttpDeleteRequest(s32 id) { http_free(id); return 0; }
HLE(libSceHttp)
s32 sceHttpAbortRequest(s32 id) {
    HttpObj* o = http_get(id);
    if (o && o->fd >= 0) shutdown(o->fd, SHUT_RDWR);
    return 0;
}
HLE(libSceHttp)
s32 sceHttpAddRequestHeader(s32 id, const char* name, const char* value, s32 mode) {
    HttpObj* o = http_get(id);
    if (!o) return HTTP_ERR_INVALID_ID;
    if (mode == 0) // overwrite
        for (int i = 0; i < o->nhdr; i++)
            if (!strcasecmp(o->hdr[i].name, name)) { free(o->hdr[i].value); o->hdr[i].value = strdup(value); return 0; }
    if (o->nhdr < MAX_HDR) {
        o->hdr[o->nhdr].name = strdup(name);
        o->hdr[o->nhdr].value = strdup(value);
        o->nhdr++;
    }
    return 0;
}
HLE(libSceHttp)
s32 sceHttpRemoveRequestHeader(s32 id, const char* name) {
    HttpObj* o = http_get(id);
    if (!o) return HTTP_ERR_INVALID_ID;
    for (int i = 0; i < o->nhdr; i++)
        if (!strcasecmp(o->hdr[i].name, name)) {
            free(o->hdr[i].name); free(o->hdr[i].value);
            o->hdr[i--] = o->hdr[--o->nhdr];
        }
    return 0;
}
HLE(libSceHttp)
s32 sceHttpSetRequestContentLength(s32 id, u64 len) { HttpObj* o = http_get(id); if (o) o->content_length = len; return 0; }
HLE(libSceHttp)
s32 sceHttpSetChunkedTransferEnabled(s32 id, s32 on) { HttpObj* o = http_get(id); if (o) o->chunked_send = on; return 0; }

static ssize_t io_write(HttpObj* o, const void* p, size_t n) {
    size_t done = 0;
    while (done < n) {
        ssize_t r = o->ssl ? p_SSL_write(o->ssl, (const u8*)p + done, (int)(n - done))
                           : send(o->fd, (const u8*)p + done, n - done, MSG_NOSIGNAL);
        if (r <= 0) return -1;
        done += r;
    }
    return (ssize_t)done;
}
static ssize_t io_read(HttpObj* o, void* p, size_t n) {
    if (o->ssl) {
        int r = p_SSL_read(o->ssl, p, (int)n);
        if (r <= 0) {
            int e = p_SSL_get_error(o->ssl, r);
            return e == 6 /*ZERO_RETURN*/ ? 0 : (e == 5 && r == 0 ? 0 : -1);
        }
        return r;
    }
    ssize_t r;
    do { r = recv(o->fd, p, n, 0); } while (r < 0 && errno == EINTR);
    return r;
}
// buffered reads for the response
static int fill(HttpObj* o) {
    if (o->buf_pos < o->buf_len) return 1;
    if (!o->buf) o->buf = malloc(65536);
    if (!o->buf) { o->read_error = HTTP_ERR_NETWORK; return 0; }
    ssize_t r = io_read(o, o->buf, 65536);
    if (r < 0) o->read_error = HTTP_ERR_NETWORK;
    if (r <= 0) return 0;
    o->buf_len = r;
    o->buf_pos = 0;
    return 1;
}
// A return of cap means the rest of the line was consumed but did not fit.
static int read_http_line(HttpObj* o, char* line, size_t cap, int chunk_size_line) {
    size_t n = 0;
    int truncated = 0, saw_cr = 0;
    while (1) {
        if (!fill(o)) return -1;
        char c = (char)o->buf[o->buf_pos++];
        if (c == '\n') break;
        if (chunk_size_line) {
            // A CR is a terminator only immediately before LF; NUL and
            // other controls cannot be hidden by C-string parsing.
            unsigned char byte = (unsigned char)c;
            if (saw_cr || (byte < 0x20 && c != '\r' && c != '\t') || byte == 0x7f) return -1;
            saw_cr = c == '\r';
        }
        if (c != '\r') {
            if (n + 1 < cap) line[n++] = c;
            else truncated = 1;
        }
    }
    line[n] = 0;
    return truncated ? (int)cap : (int)n;
}
static int read_line(HttpObj* o, char* line, size_t cap) {
    return read_http_line(o, line, cap, 0);
}

static s32 http_connect(HttpObj* o) {
    struct in_addr a;
    if (resolve4(o->host, &a)) {
        d1_log("[http] %s: host not found (is the lab network up? d1-linux.sh net-up)", o->host);
        return HTTP_ERR_NODNS;
    }
    o->fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    struct sockaddr_in sa = {.sin_family = AF_INET, .sin_port = htons(o->port), .sin_addr = a};
    struct timeval tv = {15, 0};
    if (o->connect_timeout_us) { tv.tv_sec = o->connect_timeout_us / 1000000; tv.tv_usec = o->connect_timeout_us % 1000000; }
    setsockopt(o->fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (connect(o->fd, (struct sockaddr*)&sa, sizeof sa)) {
        char ip[32];
        inet_ntop(AF_INET, &a, ip, sizeof ip);
        d1_log("[http] connect %s (%s:%u) failed: %s", o->host, ip, o->port, strerror(errno));
        http_close(o);
        return HTTP_ERR_NETWORK;
    }
    struct timeval rt = {60, 0};
    setsockopt(o->fd, SOL_SOCKET, SO_RCVTIMEO, &rt, sizeof rt);
    if (!strcasecmp(o->scheme, "https")) {
        if (ssl_init()) { http_close(o); return HTTP_ERR_NETWORK; }
        o->ssl = p_SSL_new(ssl_ctx);
        p_SSL_set_fd(o->ssl, D1_OSFD(o->fd));
        p_SSL_ctrl(o->ssl, 55 /*SET_TLSEXT_HOSTNAME*/, 0, o->host);
        if (p_SSL_connect(o->ssl) != 1) {
            d1_log("[http] TLS handshake with %s:%u failed", o->host, o->port);
            http_close(o);
            return HTTP_ERR_NETWORK;
        }
    }
    return 0;
}

HLE(libSceHttp)
s32 sceHttpSendRequest(s32 id, const void* body, u64 size) {
    HttpObj* o = http_get(id);
    if (!o || o->kind != 3) return HTTP_ERR_INVALID_ID;
    http_close(o);
    o->status = 0; o->has_len = 0; o->resp_len = o->resp_read = 0; o->resp_chunked = 0;
    o->chunk_left = 0; o->eof = 0; o->read_error = 0; o->buf_len = o->buf_pos = 0;
    for (int i = 0; i < o->nrhdr; i++) { free(o->rhdr[i].name); free(o->rhdr[i].value); }
    o->nrhdr = 0;
    s32 r = http_connect(o);
    if (r) return r;
    // request head
    size_t cap = 8192 + o->nhdr * 512, n = 0;
    char* head = malloc(cap);
    int default_port = !strcasecmp(o->scheme, "https") ? 443 : 80;
    n += snprintf(head + n, cap - n, "%s %s HTTP/1.1\r\n", o->method, o->path);
    if (o->port == default_port) n += snprintf(head + n, cap - n, "Host: %s\r\n", o->host);
    else n += snprintf(head + n, cap - n, "Host: %s:%u\r\n", o->host, o->port);
    if (o->ua[0]) n += snprintf(head + n, cap - n, "User-Agent: %s\r\n", o->ua);
    // Play together: the servers learn this game's address among the players only from this header
    if (d1_net_self()) n += snprintf(head + n, cap - n, "X-D1-Net-Self: %s\r\n", g_self_text);
    int have_len = 0;
    for (int i = 0; i < o->nhdr; i++) {
        if (!strcasecmp(o->hdr[i].name, "Content-Length")) have_len = 1;
        if (!strcasecmp(o->hdr[i].name, "Connection") || !strcasecmp(o->hdr[i].name, "Host")) continue;
        n += snprintf(head + n, cap - n, "%s: %s\r\n", o->hdr[i].name, o->hdr[i].value);
    }
    u64 blen = body ? size : 0;
    if (!have_len && (blen || o->content_length || !strcmp(o->method, "POST") || !strcmp(o->method, "PUT")))
        n += snprintf(head + n, cap - n, "Content-Length: %lu\r\n", (unsigned long)(blen ? blen : o->content_length));
    n += snprintf(head + n, cap - n, "Connection: close\r\n\r\n");
    int ok = io_write(o, head, n) >= 0 && (!blen || io_write(o, body, blen) >= 0);
    free(head);
    if (!ok) { http_close(o); return HTTP_ERR_NETWORK; }
    // response head
    char line[4096];
    if (read_line(o, line, sizeof line) < 0 || strncmp(line, "HTTP/", 5)) {
        d1_log("[http] %s %s://%s%s: no response", o->method, o->scheme, o->host, o->path);
        http_close(o);
        return HTTP_ERR_BAD_RESPONSE;
    }
    o->status = atoi(strchr(line, ' ') ? strchr(line, ' ') + 1 : "0");
    int conn_close = 1;
    int line_size;
    while ((line_size = read_line(o, line, sizeof line)) > 0) {
        char* c = strchr(line, ':');
        if (!c) continue;
        *c = 0;
        char* v = c + 1;
        while (*v == ' ') v++;
        if (o->nrhdr < MAX_HDR) { o->rhdr[o->nrhdr].name = strdup(line); o->rhdr[o->nrhdr].value = strdup(v); o->nrhdr++; }
        if (!strcasecmp(line, "Content-Length")) { o->has_len = 1; o->resp_len = strtoull(v, NULL, 10); }
        if (!strcasecmp(line, "Transfer-Encoding") && strcasestr(v, "chunked")) o->resp_chunked = 1;
    }
    if (line_size < 0) { o->status = 0; http_close(o); return o->read_error ? o->read_error : HTTP_ERR_BAD_RESPONSE; }
    (void)conn_close;
    if (!strcmp(o->method, "HEAD") || o->status == 204 || o->status == 304) {
        o->has_len = 1; o->resp_len = 0; o->resp_chunked = 0; // metadata may describe a body not sent
    }
    d1_log("[http] %s %s://%s:%u%s -> %d%s", o->method, o->scheme, o->host, o->port, o->path, o->status,
           o->resp_chunked ? " (chunked)" : "");
    return 0;
}
HLE(libSceHttp)
s32 sceHttpGetStatusCode(s32 id, s32* code) {
    HttpObj* o = http_get(id);
    if (!o) return HTTP_ERR_INVALID_ID;
    if (!o->status) return HTTP_ERR_BEFORE_SEND;
    *code = o->status;
    return 0;
}
HLE(libSceHttp)
s32 sceHttpGetResponseContentLength(s32 id, s32* result, u64* len) {
    HttpObj* o = http_get(id);
    if (!o) return HTTP_ERR_INVALID_ID;
    if (!o->status) return HTTP_ERR_BEFORE_SEND;
    *result = o->has_len && !o->resp_chunked ? 0 : HTTP_ERR_NO_CONTENT_LENGTH;
    *len = o->has_len ? o->resp_len : 0;
    return 0;
}
// Chunk sizes are unsigned hexadecimal digits, optionally followed by an
// extension. strtoull alone accepts signs and treats a non-number as zero.
static int chunk_size(const char* line, u64* out) {
    size_t digits = strspn(line, "0123456789abcdefABCDEF");
    if (!digits) return 0;
    const char* tail = line + digits;
    while (*tail == ' ' || *tail == '\t') tail++;
    if (*tail && *tail != ';') return 0;
    errno = 0;
    char* end;
    unsigned long long value = strtoull(line, &end, 16);
    if (errno == ERANGE || end != line + digits) return 0;
    *out = (u64)value;
    return 1;
}

HLE(libSceHttp)
s32 sceHttpReadData(s32 id, u8* data, u64 size) {
    HttpObj* o = http_get(id);
    if (!o) return HTTP_ERR_INVALID_ID;
    if (!o->status) return HTTP_ERR_BEFORE_SEND;
    if (!size) return 0;
    if (o->read_error) return o->read_error;
    if (o->eof) return 0;
    u64 got = 0;
    while (got < size) {
        if (o->resp_chunked) {
            if (o->chunk_left == 0) {
                char line[128];
                int n;
                if ((o->resp_read && read_line(o, line, sizeof line) != 0) ||
                    (n = read_http_line(o, line, sizeof line, 1)) <= 0 ||
                    (n < (int)sizeof line && strlen(line) != (size_t)n) ||
                    (n == (int)sizeof line && !strchr(line, ';'))) {
                    if (!o->read_error) o->read_error = HTTP_ERR_BAD_RESPONSE;
                    break;
                }
                if (!chunk_size(line, &o->chunk_left)) {
                    o->read_error = HTTP_ERR_BAD_RESPONSE;
                    break;
                }
                o->resp_read = 1;
                if (o->chunk_left == 0) {
                    // The body ends after any trailers and their terminating empty line.
                    do { n = read_line(o, line, sizeof line); } while (n > 0);
                    if (n < 0 && !o->read_error) o->read_error = HTTP_ERR_BAD_RESPONSE;
                    o->eof = 1;
                    break;
                }
            }
        } else if (o->has_len && o->resp_read >= o->resp_len) {
            o->eof = 1;
            break;
        }
        if (!fill(o)) {
            if (!o->read_error && (o->resp_chunked || (o->has_len && o->resp_read < o->resp_len)))
                o->read_error = HTTP_ERR_BAD_RESPONSE;
            o->eof = 1;
            break;
        }
        u64 avail = o->buf_len - o->buf_pos;
        u64 want = size - got;
        if (o->resp_chunked && want > o->chunk_left) want = o->chunk_left;
        if (!o->resp_chunked && o->has_len && want > o->resp_len - o->resp_read) want = o->resp_len - o->resp_read;
        if (want > avail) want = avail;
        memcpy(data + got, o->buf + o->buf_pos, want);
        o->buf_pos += want;
        got += want;
        if (o->resp_chunked) o->chunk_left -= want;
        else o->resp_read += want;
        if (got && o->buf_pos >= o->buf_len && !o->resp_chunked) break; // return what we have
    }
    return got ? (s32)got : o->read_error;
}

// URI helpers
HLE(libSceHttp)
s32 sceHttpUriEscape(char* out, u64* require, u64 prepare, const char* in) {
    static const char* hex = "0123456789ABCDEF";
    u64 need = 1;
    for (const u8* p = (const u8*)in; *p; p++)
        need += (isalnum(*p) || strchr("-_.~", *p)) ? 1 : 3;
    if (require) *require = need;
    if (!out) return 0;
    if (prepare < need) return HTTP_ERR_INSUFFICIENT;
    char* o = out;
    for (const u8* p = (const u8*)in; *p; p++) {
        if (isalnum(*p) || strchr("-_.~", *p)) *o++ = (char)*p;
        else { *o++ = '%'; *o++ = hex[*p >> 4]; *o++ = hex[*p & 15]; }
    }
    *o = 0;
    return 0;
}
typedef struct { u8 opaque; u8 pad[7]; char *scheme, *username, *password, *hostname, *path, *query, *fragment;
                 u16 port; u8 reserved[10]; } UriElement;
HLE(libSceHttp)
s32 sceHttpUriParse(UriElement* out, const char* src, void* pool, u64* require, u64 prepare) {
    if (!src) return HTTP_ERR_INVALID_URL;
    size_t L = strlen(src);
    u64 need = L + 16;
    if (require) *require = need;
    if (!out) return 0;
    if (!pool) return 0;
    if (prepare < need) return HTTP_ERR_INSUFFICIENT;
    char* s = pool;
    char* d = s;
    memset(out, 0, sizeof *out);
    const char* p = strstr(src, "://");
    char* empty = d; *d++ = 0;
    out->username = out->password = out->query = out->fragment = empty;
    if (!p) {
        out->opaque = 1;
        out->scheme = empty;
        out->hostname = empty;
        out->path = d; strcpy(d, src); d += L + 1;
        return 0;
    }
    out->scheme = d; memcpy(d, src, p - src); d += p - src; *d++ = 0;
    p += 3;
    const char* end = p + strcspn(p, "/?#");
    const char* at = memchr(p, '@', end - p);
    if (at) {
        const char* col = memchr(p, ':', at - p);
        out->username = d; memcpy(d, p, (col ? col : at) - p); d += (col ? col : at) - p; *d++ = 0;
        if (col) { out->password = d; memcpy(d, col + 1, at - col - 1); d += at - col - 1; *d++ = 0; }
        p = at + 1;
    }
    const char* col = memchr(p, ':', end - p);
    out->hostname = d; memcpy(d, p, (col ? col : end) - p); d += (col ? col : end) - p; *d++ = 0;
    out->port = col ? (u16)atoi(col + 1) : (!strcasecmp(out->scheme, "https") ? 443 : 80);
    const char* q = strchr(end, '?');
    const char* f = strchr(end, '#');
    const char* pend = q ? q : f ? f : end + strlen(end);
    out->path = d; memcpy(d, end, pend - end); d += pend - end; *d++ = 0;
    if (q) { const char* qe = f ? f : q + strlen(q); out->query = d; memcpy(d, q, qe - q); d += qe - q; *d++ = 0; }
    if (f) { out->fragment = d; strcpy(d, f); d += strlen(f) + 1; }
    return 0;
}

// ==========================================================================================
// libScePosix sockets (BSD calls: -1 and errno on failure). Destiny's BAP connection to the
// game servers uses these, not the sceNet* set.
static int px_fail(int linux_errno) {
    net_fail(linux_errno);
    *d1_guest_errno() = net_errno;
    return -1;
}
static int px_ret(s32 r) { // sceNet result -> POSIX
    if (r < 0 && ((u32)r & 0xffffff00u) == 0x80410100u) { *d1_guest_errno() = r & 0xff; return -1; }
    return r;
}
HLE(libScePosix, socket)
int px_socket(int domain, int type, int proto) {
    int nb = type & 0x20000000; // SOCK_NONBLOCK
    int t = type & 0xffff;
    if (domain != 2 || (t != 1 && t != 2)) return px_fail(EAFNOSUPPORT);
    int fd = socket(AF_INET, (t == 1 ? SOCK_STREAM : SOCK_DGRAM) | SOCK_CLOEXEC | (nb ? SOCK_NONBLOCK : 0), proto);
    if (fd < 0) return px_fail(errno);
    if (atomic_fetch_sub(&sock_log_budget, 1) > 0) d1_log("[net] posix socket (%s) -> %d", t == 1 ? "tcp" : "udp", fd);
    return fd;
}
HLE(libScePosix, bind)
int px_bind(int s, const u8* a, u32 l) { return px_ret(sceNetBind(s, a, l)); }
HLE(libScePosix, connect)
int px_connect(int s, const u8* a, u32 l) { return px_ret(sceNetConnect(s, a, l)); }
HLE(libScePosix, listen)
int px_listen(int s, int b) { return listen(s, b) ? px_fail(errno) : 0; }
HLE(libScePosix, accept)
int px_accept(int s, u8* a, u32* l) { return px_ret(sceNetAccept(s, a, l)); }
HLE(libScePosix, shutdown)
int px_shutdown(int s, int how) { return shutdown(s, how) ? px_fail(errno) : 0; }
HLE(libScePosix, recv)
s64 px_recv(int s, void* b, u64 n, int f) {
    ssize_t r = recv(s, b, n, map_msg_flags(f) & ~MSG_NOSIGNAL);
    return r < 0 ? px_fail(errno) : r;
}
HLE(libScePosix, recvfrom)
s64 px_recvfrom(int s, void* b, u64 n, int f, u8* a, u32* l) {
    struct sockaddr_in h;
    socklen_t hl = sizeof h;
    ssize_t r = recvfrom(s, b, n, map_msg_flags(f) & ~MSG_NOSIGNAL, (struct sockaddr*)&h, &hl);
    if (r < 0) return px_fail(errno);
    if (a && (size_t)hl >= sizeof(struct sockaddr_in)) to_guest_addr(&h, a, l);
    return r;
}
HLE(libScePosix, sendto)
s64 px_sendto(int s, const void* b, u64 n, int f, const u8* a, u32 l) {
    ssize_t r;
    if (a) {
        struct sockaddr_in h;
        to_host_addr(a, &h);
        if (contained_refuses(&h)) return px_fail(ECONNREFUSED);
        r = sendto(s, b, n, map_msg_flags(f), (struct sockaddr*)&h, sizeof h);
    } else {
        r = send(s, b, n, map_msg_flags(f));
    }
    return r < 0 ? px_fail(errno) : r;
}
static int name_common(int s, u8* a, u32* l, int peer) {
    struct sockaddr_in h;
    socklen_t hl = sizeof h;
    if ((peer ? getpeername : getsockname)(s, (struct sockaddr*)&h, &hl)) return px_fail(errno);
    if (!peer && d1_net_self() && s >= 0 && s < (int)sizeof bound_any && bound_any[s] && ntohl(h.sin_addr.s_addr) == self_host())
        h.sin_addr.s_addr = 0; // bound to any: shown as it was asked for
    to_guest_addr(&h, a, l);
    return 0;
}
HLE(libScePosix, getsockname)
int px_getsockname(int s, u8* a, u32* l) { return name_common(s, a, l, 0); }
HLE(libScePosix, getpeername)
int px_getpeername(int s, u8* a, u32* l) { return name_common(s, a, l, 1); }
// BSD SO_SNDTIMEO / SO_RCVTIMEO (0x1005 / 0x1006) take a timeval, like Linux
HLE(libScePosix, setsockopt)
int px_setsockopt(int s, int level, int opt, const void* v, u32 len) {
    if (level == 0xffff && (opt == 0x1005 || opt == 0x1006)) {
        if (setsockopt(s, SOL_SOCKET, opt == 0x1005 ? SO_SNDTIMEO : SO_RCVTIMEO, v, sizeof(struct timeval)))
            return px_fail(errno);
        return 0;
    }
    return px_ret(sceNetSetsockopt(s, level, opt, v, len));
}
HLE(libScePosix, getsockopt)
int px_getsockopt(int s, int level, int opt, void* v, u32* len) { return px_ret(sceNetGetsockopt(s, level, opt, v, len)); }
// FreeBSD and glibc agree on fd_set (a bit per descriptor, 1024 of them) and struct timeval
HLE(libScePosix, select)
int px_select(int n, fd_set* r, fd_set* w, fd_set* e, struct timeval* tv) {
#ifdef _WIN32
    // the guest fd_set is a bit per descriptor; only sockets can be waited on (anything else counts as not ready)
    u8* gr = (u8*)r; u8* gw = (u8*)w;
    WSAPOLLFD p[256]; int fds[256], k = 0;
    for (int fd = 0; fd < n && fd < 1024 && k < 256; fd++) {
        int ir = gr && ((gr[fd >> 3] >> (fd & 7)) & 1), iw = gw && ((gw[fd >> 3] >> (fd & 7)) & 1);
        SOCKET s = (SOCKET)d1n_native(fd);
        if ((!ir && !iw) || s == INVALID_SOCKET) continue;
        p[k].fd = s; p[k].revents = 0; p[k].events = (short)((ir ? POLLRDNORM : 0) | (iw ? POLLWRNORM : 0)); fds[k++] = fd;
    }
    if (gr) memset(gr, 0, 128);
    if (gw) memset(gw, 0, 128);
    if (e) memset(e, 0, 128);
    int res = WSAPoll(p, k, tv ? (int)(tv->tv_sec * 1000 + tv->tv_usec / 1000) : -1);
    if (res < 0) return px_fail(EINVAL);
    res = 0;
    for (int i = 0; i < k; i++) {
        if (gr && (p[i].revents & (POLLRDNORM | POLLHUP | POLLERR))) { gr[fds[i] >> 3] |= 1 << (fds[i] & 7); res++; }
        if (gw && (p[i].revents & POLLWRNORM)) { gw[fds[i] >> 3] |= 1 << (fds[i] & 7); res++; }
    }
    return res;
#else
    int res = select(n, r, w, e, tv);
    return res < 0 ? px_fail(errno) : res;
#endif
}

// value of a response header of an HTTP request, or NULL
static const char* http_resp_header(int id, const char* name) {
    HttpObj* o = http_get(id);
    if (!o) return NULL;
    for (int i = 0; i < o->nrhdr; i++)
        if (!strcasecmp(o->rhdr[i].name, name)) return o->rhdr[i].value;
    return NULL;
}

// ==========================================================================================
// libSceNpWebApi: PSN's web API, sent as plain HTTP to the shadNet web API server that the
// This PC responder provides (D1_WEBAPI_SERVER, default http://127.0.0.1:31315), the same way
// the emulator fork does it.
#define WEBAPI_ERR_INVALID_ID ((s32)0x80552904)
#define MAX_WREQ 128
typedef struct { int used; int tmpl, conn, req; char method[8]; char path[2048]; char ctype[128]; u64 clen; } WReq;
static WReq wreq[MAX_WREQ];
static pthread_mutex_t wreq_lock = PTHREAD_MUTEX_INITIALIZER;
static atomic_int next_webapi_id = 1;
#define WREQ_BASE 0x10000

static WReq* wreq_get(s64 id) {
    s64 i = id - WREQ_BASE;
    return i >= 0 && i < MAX_WREQ && wreq[i].used ? &wreq[i] : NULL;
}
static const char* webapi_server(void) {
    const char* s = getenv("D1_WEBAPI_SERVER");
    return s && *s ? s : "http://127.0.0.1:31315";
}

// A fireteam invitation, sent the way the game's roster means it (no PSN dialog to pick people): the session web
// API's invitation request, a multipart body with one JSON part. 1 when the server took it.
PS4_SYSV_ABI int d1_invite_send(const char* session, const char* const* to, int n, const char* message) {
    char tok[256];
    if (!session || !*session || n <= 0) return 0;
    if (!d1_shadnet_token(tok, sizeof tok)) {
        d1_log("[fireteam] invitation not sent: not signed in to shadNet");
        return 0;
    }
    char json[1024];
    size_t j = (size_t)snprintf(json, sizeof json, "{\"to\":[");
    for (int i = 0; i < n && j < sizeof json - 40; i++) {
        j += (size_t)snprintf(json + j, sizeof json - j, "%s\"", i ? "," : "");
        for (const char* c = to[i]; *c && j < sizeof json - 40; c++)
            if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '_' || *c == '-') json[j++] = *c;
        json[j++] = '"';
    }
    j += (size_t)snprintf(json + j, sizeof json - j, "]");
    if (message && *message) {
        j += (size_t)snprintf(json + j, sizeof json - j, ",\"message\":\"");
        for (const char* c = message; *c && j < sizeof json - 8; c++) {
            if (*c == '"' || *c == '\\') json[j++] = '\\';
            json[j++] = (unsigned char)*c < 0x20 ? ' ' : *c;
        }
        json[j++] = '"';
    }
    j += (size_t)snprintf(json + j, sizeof json - j, "}");
    char body[1400];
    int blen = snprintf(body, sizeof body,
                        "--d1nativeinvite\r\nContent-Type: application/json; charset=utf-8\r\n"
                        "Content-Description: invitation-request\r\n\r\n%s\r\n--d1nativeinvite--\r\n", json);
    char url[2300], auth[300];
    int t = sceHttpCreateTemplate(1, "libhttp", 2, 0);
    int c = sceHttpCreateConnectionWithURL(t, webapi_server(), 1);
    snprintf(url, sizeof url, "%s/v1/sessions/%s/invitations", webapi_server(), session);
    int r = sceHttpCreateRequest2(c, "POST", url, (u64)blen);
    s32 code = 0;
    if (r > 0) {
        sceHttpAddRequestHeader(r, "Content-Type", "multipart/mixed; boundary=d1nativeinvite", 0);
        snprintf(auth, sizeof auth, "Bearer %s", tok);
        sceHttpAddRequestHeader(r, "Authorization", auth, 0);
        if (sceHttpSendRequest(r, body, (u64)blen) == 0) sceHttpGetStatusCode(r, &code);
        sceHttpDeleteRequest(r);
    }
    if (c > 0) sceHttpDeleteConnection(c);
    if (t > 0) sceHttpDeleteTemplate(t);
    d1_log("[fireteam] invitation to %s%s for session %s: %s (HTTP %d)", to[0], n > 1 ? " and others" : "", session,
           code == 200 || code == 204 ? "sent" : "not sent", code);
    return code == 200 || code == 204;
}

HLE(libSceNpWebApi)
s32 sceNpWebApiInitialize(s32 http_ctx, u64 pool) { TRACE(); return 1; }
HLE(libSceNpWebApi)
s32 sceNpWebApiTerminate(s32 ctx) { return 0; }
HLE(libSceNpWebApi)
s32 sceNpWebApiCreateContext(s32 lib, const void* online_id) { return atomic_fetch_add(&next_webapi_id, 1); }
HLE(libSceNpWebApi)
s32 sceNpWebApiDeleteContext(s32 ctx) { return 0; }
HLE(libSceNpWebApi)
s32 sceNpWebApiCreateHandle(s32 lib) { return atomic_fetch_add(&next_webapi_id, 1); }
HLE(libSceNpWebApi)
s32 sceNpWebApiDeleteHandle(s32 lib, s32 h) { return 0; }
// ---- push events: what shadNet tells the game (an invitation, a friend's presence) ----------------------------
// A filter lists data types ("np:service:invitation"); a service filter also names a service ("" with label
// 0xFFFFFFFF catches every event without one). A callback joins a filter to a user context. Pushes are queued by
// the shadNet thread and handed to the game on its own thread, in sceNpCheckCallback, as the real library does.
#define MAX_PUSH_FILTERS 32
#define MAX_PUSH_CBS 32
#define PUSH_TYPE_LEN 65
typedef struct { int used, id, service; char name[64]; u32 label; int ntypes; char types[8][PUSH_TYPE_LEN]; } PushFilter;
typedef struct { int used, id, ctx, filter, service; void* fn; void* arg; } PushCb;
static PushFilter push_filters[MAX_PUSH_FILTERS];
static PushCb push_cbs[MAX_PUSH_CBS];
typedef struct PushItem { struct PushItem* next; D1Push ev; char* data; } PushItem;
static PushItem *push_head, *push_tail;
static int push_queued;
static pthread_mutex_t push_lock = PTHREAD_MUTEX_INITIALIZER;

static s32 add_filter(int service, const char* name, u32 label, const char* types, u64 n) {
    pthread_mutex_lock(&push_lock);
    int i;
    for (i = 0; i < MAX_PUSH_FILTERS && push_filters[i].used; i++) {}
    if (i == MAX_PUSH_FILTERS) { pthread_mutex_unlock(&push_lock); return (s32)0x80552905; }
    PushFilter* f = &push_filters[i];
    memset(f, 0, sizeof *f);
    f->used = 1;
    f->id = atomic_fetch_add(&next_webapi_id, 1);
    f->service = service;
    f->label = label;
    snprintf(f->name, sizeof f->name, "%s", name ? name : "");
    for (u64 k = 0; types && k < n && k < 8; k++) snprintf(f->types[f->ntypes++], PUSH_TYPE_LEN, "%.64s", types + k * PUSH_TYPE_LEN);
    s32 id = f->id;
    char list[600] = "";
    for (int k = 0; k < f->ntypes; k++) snprintf(list + strlen(list), sizeof list - strlen(list), "%s%s", k ? ", " : "", f->types[k]);
    pthread_mutex_unlock(&push_lock);
    d1_log("[webapi] push filter %d%s%s: %s", id, service ? " for service " : "", service ? (name && *name ? name : "(any)") : "", list);
    return id;
}
static s32 del_filter(s32 id) {
    pthread_mutex_lock(&push_lock);
    for (int i = 0; i < MAX_PUSH_FILTERS; i++) if (push_filters[i].used && push_filters[i].id == id) push_filters[i].used = 0;
    pthread_mutex_unlock(&push_lock);
    return 0;
}
static s32 add_cb(int service, s32 ctx, s32 filter, void* fn, void* arg) {
    pthread_mutex_lock(&push_lock);
    int i;
    for (i = 0; i < MAX_PUSH_CBS && push_cbs[i].used; i++) {}
    if (i == MAX_PUSH_CBS) { pthread_mutex_unlock(&push_lock); return (s32)0x80552905; }
    push_cbs[i] = (PushCb){1, atomic_fetch_add(&next_webapi_id, 1), ctx, filter, service, fn, arg};
    s32 id = push_cbs[i].id;
    pthread_mutex_unlock(&push_lock);
    return id;
}
static s32 del_cb(s32 id) {
    pthread_mutex_lock(&push_lock);
    for (int i = 0; i < MAX_PUSH_CBS; i++) if (push_cbs[i].used && push_cbs[i].id == id) push_cbs[i].used = 0;
    pthread_mutex_unlock(&push_lock);
    return 0;
}

HLE(libSceNpWebApi)
s32 sceNpWebApiCreatePushEventFilter(s32 lib, const char* p, u64 n) { return add_filter(0, NULL, 0, p, n); }
HLE(libSceNpWebApi)
s32 sceNpWebApiDeletePushEventFilter(s32 lib, s32 f) { return del_filter(f); }
HLE(libSceNpWebApi)
s32 sceNpWebApiCreateServicePushEventFilter(s32 lib, s32 h, const char* svc, u32 label, const char* p, u64 n) {
    return add_filter(1, svc, label, p, n);
}
HLE(libSceNpWebApi)
s32 sceNpWebApiDeleteServicePushEventFilter(s32 lib, s32 f) { return del_filter(f); }
HLE(libSceNpWebApi)
s32 sceNpWebApiRegisterPushEventCallback(s32 ctx, s32 f, void* cb, void* arg) { return add_cb(0, ctx, f, cb, arg); }
HLE(libSceNpWebApi)
s32 sceNpWebApiUnregisterPushEventCallback(s32 ctx, s32 id) { return del_cb(id); }
HLE(libSceNpWebApi)
s32 sceNpWebApiRegisterServicePushEventCallback(s32 ctx, s32 f, void* cb, void* arg) { return add_cb(1, ctx, f, cb, arg); }
HLE(libSceNpWebApi)
s32 sceNpWebApiUnregisterServicePushEventCallback(s32 ctx, s32 id) { return del_cb(id); }

// ---- fireteam invitations ----------------------------------------------------------------------------------
// A sessionInvitation push is kept here and shown in the corner (ui.c); accepting it gives the game the system
// service event SESSION_INVITATION, which opens the game's own "join fireteam" screens.
#define MAX_INVITES 8
static D1Invite invites[MAX_INVITES];
static int ninvites;
static pthread_mutex_t invite_lock = PTHREAD_MUTEX_INITIALIZER;
static s64 now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return (s64)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
static const char* extd(const D1Push* ev, const char* key) {
    for (int i = 0; i < ev->nextd; i++) if (!strcmp(ev->extd[i].key, key)) return ev->extd[i].value;
    return NULL;
}
static void keep_invite(const D1Push* ev) {
    const char* session = extd(ev, "sessionId");
    const char* inv = extd(ev, "invitationId");
    const char* until = extd(ev, "validUntil");
    if (!session || !*session) return;
    pthread_mutex_lock(&invite_lock);
    for (int i = 0; i < ninvites; i++)
        if (inv && !strcmp(invites[i].invitation, inv)) { memmove(&invites[i], &invites[i + 1], (ninvites - i - 1) * sizeof *invites); ninvites--; break; }
    if (ninvites == MAX_INVITES) { memmove(&invites[0], &invites[1], (MAX_INVITES - 1) * sizeof *invites); ninvites--; }
    D1Invite* d = &invites[ninvites++];
    memset(d, 0, sizeof *d);
    snprintf(d->invitation, sizeof d->invitation, "%s", inv ? inv : "");
    snprintf(d->session, sizeof d->session, "%s", session);
    snprintf(d->from, sizeof d->from, "%s", ev->from);
    d->from_account = ev->from_account;
    if (!d->from_account && extd(ev, "fromAccountId")) d->from_account = strtoull(extd(ev, "fromAccountId"), NULL, 10);
    d->valid_until_ms = until ? strtoll(until, NULL, 10) : 0;
    pthread_mutex_unlock(&invite_lock);
    d1_log("[fireteam] %s invited you (session %s); hold Y to join, N to ignore", ev->from[0] ? ev->from : "someone", session);
}
int d1_invites(D1Invite* out, int max) {
    pthread_mutex_lock(&invite_lock);
    s64 now = now_ms();
    int n = 0;
    for (int i = 0; i < ninvites; i++) {
        if (invites[i].valid_until_ms && now > invites[i].valid_until_ms) continue;
        if (n < max) out[n] = invites[i];
        n++;
    }
    pthread_mutex_unlock(&invite_lock);
    return n < max ? n : max;
}
void d1_invite_decline(const char* id) {
    pthread_mutex_lock(&invite_lock);
    for (int i = 0; i < ninvites; i++)
        if (!strcmp(invites[i].invitation, id)) { memmove(&invites[i], &invites[i + 1], (ninvites - i - 1) * sizeof *invites); ninvites--; break; }
    pthread_mutex_unlock(&invite_lock);
    d1_log("[fireteam] invitation ignored");
}
int d1_invite_accept(const char* id) {
    D1Invite inv;
    int found = 0;
    pthread_mutex_lock(&invite_lock);
    for (int i = 0; i < ninvites; i++)
        if (!strcmp(invites[i].invitation, id)) {
            inv = invites[i];
            memmove(&invites[i], &invites[i + 1], (ninvites - i - 1) * sizeof *invites);
            ninvites--;
            found = 1;
            break;
        }
    pthread_mutex_unlock(&invite_lock);
    if (!found) return 0;
    // SceNpSessionInvitationEventParam, 176 bytes: session id (45+1, padding 2), invitation id (60+1, padding 3),
    // s32 flag (1: an invitation) at 112, the accepting user's online id (20) at 120 and user id at 140, the inviter's
    // online id (20) at 144 and account id at 168
    u8 p[176] = {0};
    snprintf((char*)p, 46, "%s", inv.session);
    snprintf((char*)p + 48, 61, "%s", inv.invitation);
    s32 flag = inv.invitation[0] ? 1 : 0;
    memcpy(p + 112, &flag, 4);
    memcpy(p + 120, d1_user_name(), strnlen(d1_user_name(), 16));
    s32 user = 1;
    memcpy(p + 140, &user, 4);
    memcpy(p + 144, inv.from, strnlen(inv.from, 16));
    memcpy(p + 168, &inv.from_account, 8);
    d1_sysevent_push(0x10000002, p, sizeof p); // SESSION_INVITATION
    d1_log("[fireteam] joining %s's fireteam (session %s)", inv.from[0] ? inv.from : "the", inv.session);
    return 1;
}

void d1_webapi_push(const D1Push* ev) {
    if (!strcmp(ev->service, "sessionInvitation")) keep_invite(ev);
    PushItem* it = calloc(1, sizeof *it);
    it->ev = *ev;
    if (ev->data_len) {
        it->data = malloc(ev->data_len + 1);
        memcpy(it->data, ev->data, ev->data_len);
        it->data[ev->data_len] = 0;
    }
    it->ev.data = it->data;
    pthread_mutex_lock(&push_lock);
    if (push_queued >= 256) { // nobody is taking them (the game never asked): drop the oldest
        PushItem* old = push_head;
        push_head = old->next;
        if (!push_head) push_tail = NULL;
        free(old->data);
        free(old);
        push_queued--;
    }
    if (push_tail) push_tail->next = it; else push_head = it;
    push_tail = it;
    push_queued++;
    pthread_mutex_unlock(&push_lock);
}

// PushPeerAddress: the online id (16 + terminator + 3) and s32 platform
typedef struct { char id[16]; char term; char pad[3]; s32 platform; } PeerAddr;
typedef void (PS4_SYSV_ABI *BasicPushFn)(s32, s32, const PeerAddr*, const PeerAddr*, const char*, const char*, u64, void*);
typedef void (PS4_SYSV_ABI *ServicePushFn)(s32, s32, const char*, u32, const PeerAddr*, const PeerAddr*, const char*, const char*, u64, void*);

static int filter_matches(const PushFilter* f, const D1Push* ev) {
    int has_service = ev->service[0] != 0;
    if (f->service) {
        int catch_all = !f->name[0] && f->label == 0xFFFFFFFFu;
        if (catch_all ? has_service : (!has_service || strcmp(f->name, ev->service))) return 0;
    } else if (has_service) {
        return 0; // a basic filter sees only events without a service
    }
    for (int i = 0; i < f->ntypes; i++) if (!strcmp(f->types[i], ev->type)) return 1;
    return 0;
}

// D1_TEST_PUSH=1 (lab): 40 s after the game registers a push callback, hand it a friend and then a presence push as
// if a friend had come online, to exercise the callbacks when nobody else is on the server.
static void test_push(void) {
    static time_t first;
    static int stage;
    if (stage >= 2 || !getenv("D1_TEST_PUSH")) return;
    if (!first) {
        pthread_mutex_lock(&push_lock);
        for (int i = 0; i < MAX_PUSH_CBS; i++) if (push_cbs[i].used) first = time(NULL);
        pthread_mutex_unlock(&push_lock);
        return;
    }
    if (time(NULL) - first < 40 + 10 * stage) return;
    D1Push ev;
    memset(&ev, 0, sizeof ev);
    snprintf(ev.type, sizeof ev.type, "%s", stage ? "np:service:presence:onlineStatus" : "np:service:friendlist:friend");
    snprintf(ev.from, sizeof ev.from, "TestFriend");
    ev.data = "{}";
    ev.data_len = 2;
    stage++;
    d1_log("[webapi] test push %s", ev.type);
    d1_webapi_push(&ev);
}

// on the game's thread (sceNpCheckCallback)
static void drain_pushes(void) {
    test_push();
    for (;;) {
        pthread_mutex_lock(&push_lock);
        PushItem* it = push_head;
        if (it) {
            push_head = it->next;
            if (!push_head) push_tail = NULL;
            push_queued--;
        }
        PushCb cbs[MAX_PUSH_CBS];
        PushFilter fl[MAX_PUSH_CBS];
        int n = 0;
        if (it)
            for (int i = 0; i < MAX_PUSH_CBS; i++) {
                if (!push_cbs[i].used) continue;
                for (int k = 0; k < MAX_PUSH_FILTERS; k++)
                    if (push_filters[k].used && push_filters[k].id == push_cbs[i].filter &&
                        push_filters[k].service == push_cbs[i].service && filter_matches(&push_filters[k], &it->ev)) {
                        cbs[n] = push_cbs[i];
                        fl[n++] = push_filters[k];
                        break;
                    }
            }
        pthread_mutex_unlock(&push_lock);
        if (!it) return;
        const D1Push* ev = &it->ev;
        PeerAddr to = {0}, from = {0};
        memcpy(to.id, ev->to[0] ? ev->to : d1_user_name(), strnlen(ev->to[0] ? ev->to : d1_user_name(), 16));
        memcpy(from.id, ev->from, strnlen(ev->from, 16));
        char type[PUSH_TYPE_LEN] = {0};
        snprintf(type, sizeof type, "%s", ev->type);
        for (int i = 0; i < n; i++) {
            if (g_verbose >= 1 || !strcmp(ev->service, "sessionInvitation"))
                d1_log("[webapi] push %s to callback %d", ev->type, cbs[i].id);
            if (cbs[i].service)
                ((ServicePushFn)cbs[i].fn)(cbs[i].ctx, cbs[i].id, fl[i].name[0] ? fl[i].name : NULL, fl[i].label, &to, &from, type,
                                           ev->data_len ? ev->data : NULL, ev->data_len, cbs[i].arg);
            else
                ((BasicPushFn)cbs[i].fn)(cbs[i].ctx, cbs[i].id, &to, &from, type, ev->data_len ? ev->data : NULL, ev->data_len, cbs[i].arg);
        }
        free(it->data);
        free(it);
    }
}

// d1-mp platform_session::np_id encodes <handle>@<region>.np.playstation.net.
// A service ID cannot fit in the 16-byte plain handle field. Keep short names
// literal even when they are also valid base64.
static int b64v(int c) {
    return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52
         : c == '+' || c == '-' ? 62 : c == '/' || c == '_' ? 63 : -1;
}
static int np_decode_handle(const char* s, char out[128]) {
    unsigned n = 0, bits = 0, acc = 0;
    while (*s && *s != '=') {
        int v = b64v((u8)*s++);
        if (v < 0) return -1;
        acc = (acc << 6) | (unsigned)v;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            if (n >= 127 || !((acc >> bits) & 255)) return -1;
            out[n++] = (char)(acc >> bits);
        }
    }
    // Unpadded input is allowed. Reject trailing junk and noncanonical tail bits.
    if (bits == 6 || (acc & ((1u << bits) - 1))) return -1;
    if (*s && (!bits || strcmp(s, bits == 4 ? "==" : "="))) return -1;
    out[n] = 0;
    const char* at = strchr(out, '@');
    if (!at || at == out || at - out > 16) return -1;
    const char* region = at + 1;
    const char* end = strstr(region, ".np.playstation.net");
    if (!end || end == region || strcmp(end, ".np.playstation.net")) return -1;
    for (const char* p = region; p < end; ++p) {
        if (*p == '.') {
            if (p == region || p[-1] == '.' || p + 1 == end) return -1;
        } else if (!isalnum((unsigned char)*p)) return -1;
    }
    return (int)(at - out);
}

HLE(libSceNpWebApi)
s32 sceNpWebApiUtilityParseNpId(const char* s, u8* npid) {
    if (!npid) return (s32)0x80552902;
    if (!s || !*s) {
        memset(npid, 0, 36);
        return (s32)0x80552902;
    }
    char decoded[128];
    int n = (int)strnlen(s, 17);
    if (n > 16) {
        n = np_decode_handle(s, decoded);
        if (n < 0) {
            memset(npid, 0, 36);
            return (s32)0x80552902;
        }
        s = decoded;
    }
    memmove(npid, s, n);
    memset(npid + n, 0, 36 - n);
    return 0;
}

// Local Web API IDs populate only the online handle. Compare the bounded field
// even when the caller supplies a full 16-byte handle without a terminator.
static s32 np_cmp_handle(const char* a, const char* b) {
    if (!a || !b) return (s32)0x80550003;
    return strncmp(a, b, 16) ? (s32)0x80550609 : 0;
}
HLE(libSceNpCommon)
s32 sceNpCmpOnlineId(const char* a, const char* b) { return np_cmp_handle(a, b); }
HLE(libSceNpCommon)
s32 sceNpCmpNpId(const char* a, const char* b) { return np_cmp_handle(a, b); }

typedef struct { u64 len; const char* type; u8 reserved[16]; } WContent;
HLE(libSceNpWebApi)
s32 sceNpWebApiCreateRequest(s32 ctx, const char* group, const char* path, s32 method, const WContent* content, s64* out) {
    static const char* m[] = {"GET", "POST", "PUT", "DELETE", "PATCH"};
    pthread_mutex_lock(&wreq_lock);
    int i;
    for (i = 0; i < MAX_WREQ && wreq[i].used; i++) {}
    if (i == MAX_WREQ) { pthread_mutex_unlock(&wreq_lock); return (s32)0x80552905; }
    WReq* w = &wreq[i];
    memset(w, 0, sizeof *w);
    w->used = 1;
    pthread_mutex_unlock(&wreq_lock);
    snprintf(w->method, sizeof w->method, "%s", method >= 0 && method < 5 ? m[method] : "GET");
    snprintf(w->path, sizeof w->path, "%s", path ? path : "/");
    if (content) {
        w->clen = content->len;
        if (content->type) snprintf(w->ctype, sizeof w->ctype, "%s", content->type);
    }
    *out = WREQ_BASE + i;
    if (g_verbose >= 1) d1_log("[webapi] request %s %s (api group %s)", w->method, w->path, group ? group : "");
    return 0;
}
HLE(libSceNpWebApi)
s32 sceNpWebApiSendRequest(s64 id, const void* data, u64 size) {
    WReq* w = wreq_get(id);
    if (!w) return WEBAPI_ERR_INVALID_ID;
    if (!w->req) {
        w->tmpl = sceHttpCreateTemplate(1, "libhttp", 2, 0);
        char url[2300];
        snprintf(url, sizeof url, "%s", webapi_server());
        w->conn = sceHttpCreateConnectionWithURL(w->tmpl, url, 1);
        snprintf(url, sizeof url, "%s%s", webapi_server(), w->path);
        w->req = sceHttpCreateRequest2(w->conn, w->method, url, w->clen);
        if (w->req <= 0) return w->req ? w->req : WEBAPI_ERR_INVALID_ID;
        if (w->ctype[0]) sceHttpAddRequestHeader(w->req, "Content-Type", w->ctype, 0);
        // the shadNet token names the player to the session web API (who creates, joins, invites)
        char tok[256], auth[300];
        if (d1_shadnet_token(tok, sizeof tok)) {
            snprintf(auth, sizeof auth, "Bearer %s", tok);
            sceHttpAddRequestHeader(w->req, "Authorization", auth, 0);
        }
    }
    s32 r = sceHttpSendRequest(w->req, data, size);
    if (r) d1_log("[webapi] %s %s failed: 0x%08x (is the This PC responder running?)", w->method, w->path, (u32)r);
    return r;
}
HLE(libSceNpWebApi)
s32 sceNpWebApiGetHttpStatusCode(s64 id, s32* code) {
    WReq* w = wreq_get(id);
    if (!w || !w->req) return WEBAPI_ERR_INVALID_ID;
    return sceHttpGetStatusCode(w->req, code);
}
HLE(libSceNpWebApi)
s32 sceNpWebApiReadData(s64 id, void* buf, u64 size) {
    WReq* w = wreq_get(id);
    if (!w || !w->req) return WEBAPI_ERR_INVALID_ID;
    return sceHttpReadData(w->req, buf, size);
}
HLE(libSceNpWebApi)
s32 sceNpWebApiGetHttpResponseHeaderValueLength(s64 id, const char* name, u64* len) {
    WReq* w = wreq_get(id);
    if (!w || !w->req) return WEBAPI_ERR_INVALID_ID;
    const char* v = http_resp_header(w->req, name);
    if (!v) return (s32)0x80552915; // header not found
    *len = strlen(v);
    return 0;
}
HLE(libSceNpWebApi)
s32 sceNpWebApiGetHttpResponseHeaderValue(s64 id, const char* name, char* out, u64 size) {
    WReq* w = wreq_get(id);
    if (!w || !w->req) return WEBAPI_ERR_INVALID_ID;
    const char* v = http_resp_header(w->req, name);
    if (!v) return (s32)0x80552915;
    if (strlen(v) + 1 > size) return (s32)0x80552908; // insufficient size
    strcpy(out, v);
    return 0;
}
HLE(libSceNpWebApi)
s32 sceNpWebApiAbortRequest(s64 id) {
    WReq* w = wreq_get(id);
    if (w && w->req) sceHttpAbortRequest(w->req);
    return 0;
}
HLE(libSceNpWebApi)
s32 sceNpWebApiDeleteRequest(s64 id) {
    WReq* w = wreq_get(id);
    if (!w) return WEBAPI_ERR_INVALID_ID;
    if (w->req > 0) sceHttpDeleteRequest(w->req);
    if (w->conn > 0) sceHttpDeleteConnection(w->conn);
    if (w->tmpl > 0) sceHttpDeleteTemplate(w->tmpl);
    w->used = 0;
    return 0;
}
