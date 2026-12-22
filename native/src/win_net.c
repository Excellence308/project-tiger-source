// SPDX-License-Identifier: GPL-2.0-or-later
// d1native on Windows: the socket and epoll calls of hle_net.c and shadnet.c over Winsock. Descriptors the
// guest sees are small ints (win32/netcompat.h); failures set errno to the POSIX value the sources test.
// Winsock sockets are kept permanently non-blocking (FIONBIO=1) and blocking semantics are emulated with
// WSAPoll loops, eliminating the TOCTOU race on MSG_DONTWAIT across send/recv/sendto/recvfrom/sendmsg.
#ifdef _WIN32
#define D1N_IMPL
#include "netcompat.h"
#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    SOCKET s;
    unsigned char user_nb;
    int snd_timeo_ms;
    int rcv_timeo_ms;
} SockSlot;

static SockSlot socks[D1W_SOCK_MAX];
static pthread_mutex_t tab_lock = PTHREAD_MUTEX_INITIALIZER;
static INIT_ONCE wsa_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK wsa_init_cb(PINIT_ONCE o, PVOID p, PVOID* c) {
    WSADATA d;
    WSAStartup(MAKEWORD(2, 2), &d);
    return TRUE;
}
void d1n_init(void) { InitOnceExecuteOnce(&wsa_once, wsa_init_cb, NULL, NULL); }

static int map_err(int e) {
    switch (e) {
    case WSAEWOULDBLOCK: return EAGAIN;
    case WSAEINPROGRESS: return EINPROGRESS;
    case WSAEALREADY: return EALREADY;
    case WSAECONNREFUSED: return ECONNREFUSED;
    case WSAECONNRESET: case WSAECONNABORTED: return ECONNRESET;
    case WSAENOTCONN: return ENOTCONN;
    case WSAEADDRINUSE: return EADDRINUSE;
    case WSAEADDRNOTAVAIL: return EADDRNOTAVAIL;
    case WSAENETUNREACH: return ENETUNREACH;
    case WSAEHOSTUNREACH: return EHOSTUNREACH;
    case WSAEISCONN: return EISCONN;
    case WSAEMSGSIZE: return EMSGSIZE;
    case WSAETIMEDOUT: return ETIMEDOUT;
    case WSAEINTR: return EINTR;
    case WSAEINVAL: return EINVAL;
    case WSAEBADF: case WSAENOTSOCK: return EBADF;
    case WSAEAFNOSUPPORT: return EAFNOSUPPORT;
    case WSAEPROTONOSUPPORT: return EPROTONOSUPPORT;
    case WSAESHUTDOWN: case WSAENETDOWN: return EPIPE;
    case WSAEACCES: return EACCES;
    default: return e ? EIO : 0;
    }
}
static int fail(void) {
    errno = map_err(WSAGetLastError());
    return -1;
}

int d1n_is_net_fd(int fd) { return fd >= D1W_SOCK_BASE && fd < D1W_SOCK_BASE + D1W_SOCK_MAX; }

static int get_slot(int fd, SockSlot* out) {
    memset(out, 0, sizeof *out);
    out->s = INVALID_SOCKET;
    if (d1n_is_net_fd(fd)) {
        pthread_mutex_lock(&tab_lock);
        SockSlot* sl = &socks[fd - D1W_SOCK_BASE];
        if (sl->s && sl->s != INVALID_SOCKET) *out = *sl;
        pthread_mutex_unlock(&tab_lock);
    }
    if (out->s == INVALID_SOCKET) {
        WSASetLastError(WSAENOTSOCK);
        return -1;
    }
    return 0;
}

static SOCKET get(int fd) {
    SockSlot sl;
    return get_slot(fd, &sl) == 0 ? sl.s : INVALID_SOCKET;
}

static int add(SOCKET s, unsigned char user_nb) {
    u_long one = 1;
    ioctlsocket(s, FIONBIO, &one); // always non-blocking internally
    pthread_mutex_lock(&tab_lock);
    for (int i = 0; i < D1W_SOCK_MAX; i++) {
        if (!socks[i].s) {
            socks[i] = (SockSlot){.s = s, .user_nb = user_nb, .snd_timeo_ms = 0, .rcv_timeo_ms = 0};
            pthread_mutex_unlock(&tab_lock);
            return D1W_SOCK_BASE + i;
        }
    }
    pthread_mutex_unlock(&tab_lock);
    closesocket(s);
    errno = EMFILE;
    return -1;
}
uintptr_t d1n_native(int fd) { SOCKET s = get(fd); return (uintptr_t)s; }

// Wait for a non-blocking Winsock socket to become ready, respecting optional SO_*TIMEO.
static int wait_ready(SOCKET s, short events, int timeout_ms, ULONGLONG t0) {
    int rem = -1;
    if (timeout_ms > 0) {
        ULONGLONG elapsed = GetTickCount64() - t0;
        if (elapsed >= (ULONGLONG)timeout_ms) { errno = EAGAIN; return -1; }
        rem = timeout_ms - (int)elapsed;
    }
    WSAPOLLFD p = {s, events, 0};
    int r = WSAPoll(&p, 1, rem);
    if (r < 0) return fail();
    if (r == 0) { errno = EAGAIN; return -1; }
    if (p.revents & POLLNVAL) { errno = EBADF; return -1; }
    return 0;
}

// ---- epoll over WSAPoll (preserves full 64-bit ev->data union for EpEntry pointers)
#define EP_MAX 16
#define EP_ITEMS 256
static struct {
    int used, n;
    struct { int fd; uint32_t ev; uint64_t data; } it[EP_ITEMS];
} eps[EP_MAX];
static pthread_mutex_t ep_lock = PTHREAD_MUTEX_INITIALIZER;

int d1n_close(int fd) {
    if (fd >= D1W_EP_BASE && fd < D1W_EP_BASE + EP_MAX) {
        pthread_mutex_lock(&ep_lock);
        eps[fd - D1W_EP_BASE].used = 0;
        pthread_mutex_unlock(&ep_lock);
        return 0;
    }
    if (!d1n_is_net_fd(fd)) return -2;
    pthread_mutex_lock(&tab_lock);
    SOCKET s = socks[fd - D1W_SOCK_BASE].s;
    memset(&socks[fd - D1W_SOCK_BASE], 0, sizeof socks[0]);
    pthread_mutex_unlock(&tab_lock);
    if (!s) { errno = EBADF; return -1; }
    return closesocket(s) ? fail() : 0;
}

int d1n_socket(int af, int type, int proto) {
    d1n_init();
    SOCKET s = WSASocketW(af, type & ~SOCK_NONBLOCK, proto, NULL, 0, 0);
    if (s == INVALID_SOCKET) return fail();
    return add(s, (type & SOCK_NONBLOCK) ? 1 : 0);
}
int d1n_bind(int fd, const struct sockaddr* a, socklen_t l) {
    SOCKET s = get(fd);
    return s == INVALID_SOCKET || bind(s, a, l) ? fail() : 0;
}
int d1n_listen(int fd, int b) {
    SOCKET s = get(fd);
    return s == INVALID_SOCKET || listen(s, b) ? fail() : 0;
}
int d1n_connect(int fd, const struct sockaddr* a, socklen_t l) {
    SockSlot sl;
    if (get_slot(fd, &sl) < 0) return fail();
    if (!connect(sl.s, a, l)) return 0;
    int err = WSAGetLastError();
    if (err != WSAEWOULDBLOCK) return fail();
    if (sl.user_nb) { errno = EINPROGRESS; return -1; }
    ULONGLONG t0 = GetTickCount64();
    if (wait_ready(sl.s, POLLWRNORM, sl.snd_timeo_ms, t0) < 0) return -1;
    int so_err = 0;
    int so_len = sizeof so_err;
    if (getsockopt(sl.s, SOL_SOCKET, SO_ERROR, (char*)&so_err, &so_len) == 0 && so_err != 0) {
        errno = map_err(so_err);
        return -1;
    }
    return 0;
}
int d1n_accept(int fd, struct sockaddr* a, socklen_t* l) {
    SockSlot sl;
    if (get_slot(fd, &sl) < 0) return fail();
    ULONGLONG t0 = GetTickCount64();
    for (;;) {
        int n = l ? (int)*l : 0;
        SOCKET c = accept(sl.s, a, l ? &n : NULL);
        if (c != INVALID_SOCKET) {
            if (l) *l = (socklen_t)n;
            return add(c, 0);
        }
        if (WSAGetLastError() != WSAEWOULDBLOCK) return fail();
        if (sl.user_nb) { errno = EAGAIN; return -1; }
        if (wait_ready(sl.s, POLLRDNORM, sl.rcv_timeo_ms, t0) < 0) return -1;
    }
}
int d1n_nonblock(int fd, int on) {
    if (!d1n_is_net_fd(fd)) { WSASetLastError(WSAENOTSOCK); return fail(); }
    pthread_mutex_lock(&tab_lock);
    SockSlot* sl = &socks[fd - D1W_SOCK_BASE];
    if (!sl->s || sl->s == INVALID_SOCKET) {
        pthread_mutex_unlock(&tab_lock);
        WSASetLastError(WSAENOTSOCK);
        return fail();
    }
    if (on < 0) {
        int cur = sl->user_nb;
        pthread_mutex_unlock(&tab_lock);
        return cur;
    }
    sl->user_nb = (unsigned char)(on != 0);
    pthread_mutex_unlock(&tab_lock);
    return 0;
}
long long d1n_send(int fd, const void* b, size_t n, int flags) {
    SockSlot sl;
    if (get_slot(fd, &sl) < 0) return fail();
    int nonblock = sl.user_nb || (flags & MSG_DONTWAIT);
    int wf = flags & ~MSG_DONTWAIT;
    int chunk = (int)(n > 0x7fffffff ? 0x7fffffff : n);
    ULONGLONG t0 = GetTickCount64();
    for (;;) {
        int r = send(sl.s, b, chunk, wf);
        if (r >= 0) return r;
        if (WSAGetLastError() != WSAEWOULDBLOCK) return fail();
        if (nonblock) { errno = EAGAIN; return -1; }
        if (wait_ready(sl.s, POLLWRNORM, sl.snd_timeo_ms, t0) < 0) return -1;
    }
}
long long d1n_recv(int fd, void* b, size_t n, int flags) {
    SockSlot sl;
    if (get_slot(fd, &sl) < 0) return fail();
    int nonblock = sl.user_nb || (flags & MSG_DONTWAIT);
    int waitall = !nonblock && (flags & MSG_WAITALL);
    int wf = flags & ~(MSG_DONTWAIT | MSG_WAITALL);
    size_t want = n > 0x7fffffff ? 0x7fffffff : n;
    size_t got = 0;
    ULONGLONG t0 = GetTickCount64();
    for (;;) {
        int r = recv(sl.s, (char*)b + got, (int)(want - got), wf);
        if (r > 0) {
            got += (size_t)r;
            if (!waitall || got >= want) return (long long)got;
            continue;
        }
        if (r == 0) return (long long)got;
        if (WSAGetLastError() != WSAEWOULDBLOCK) return got ? (long long)got : fail();
        if (nonblock) {
            if (got) return (long long)got;
            errno = EAGAIN;
            return -1;
        }
        if (wait_ready(sl.s, POLLRDNORM, sl.rcv_timeo_ms, t0) < 0) return got ? (long long)got : -1;
    }
}
long long d1n_sendto(int fd, const void* b, size_t n, int flags, const struct sockaddr* a, socklen_t l) {
    SockSlot sl;
    if (get_slot(fd, &sl) < 0) return fail();
    int nonblock = sl.user_nb || (flags & MSG_DONTWAIT);
    int wf = flags & ~MSG_DONTWAIT;
    ULONGLONG t0 = GetTickCount64();
    for (;;) {
        int r = sendto(sl.s, b, (int)n, wf, a, l);
        if (r >= 0) return r;
        if (WSAGetLastError() != WSAEWOULDBLOCK) return fail();
        if (nonblock) { errno = EAGAIN; return -1; }
        if (wait_ready(sl.s, POLLWRNORM, sl.snd_timeo_ms, t0) < 0) return -1;
    }
}
long long d1n_recvfrom(int fd, void* b, size_t n, int flags, struct sockaddr* a, socklen_t* l) {
    SockSlot sl;
    if (get_slot(fd, &sl) < 0) return fail();
    int nonblock = sl.user_nb || (flags & MSG_DONTWAIT);
    int wf = flags & ~(MSG_DONTWAIT | MSG_WAITALL);
    ULONGLONG t0 = GetTickCount64();
    for (;;) {
        int al = l ? (int)*l : 0;
        int r = recvfrom(sl.s, b, (int)n, wf, a, l ? &al : NULL);
        if (r >= 0) {
            if (l) *l = (socklen_t)al;
            return r;
        }
        if (WSAGetLastError() != WSAEWOULDBLOCK) return fail();
        if (nonblock) { errno = EAGAIN; return -1; }
        if (wait_ready(sl.s, POLLRDNORM, sl.rcv_timeo_ms, t0) < 0) return -1;
    }
}
long long d1n_sendmsg(int fd, const struct msghdr* m, int flags) {
    SockSlot sl;
    if (get_slot(fd, &sl) < 0) return fail();
    int n = m ? m->msg_iovlen : -1;
    if (n < 0) { errno = EINVAL; return -1; }
    WSABUF stack_wb[16];
    WSABUF* wb = n <= 16 ? stack_wb : (WSABUF*)malloc((size_t)n * sizeof(WSABUF));
    if (!wb) { errno = ENOMEM; return -1; }
    for (int i = 0; i < n; i++) {
        wb[i].buf = m->msg_iov[i].iov_base;
        wb[i].len = (ULONG)m->msg_iov[i].iov_len;
    }
    int nonblock = sl.user_nb || (flags & MSG_DONTWAIT);
    ULONGLONG t0 = GetTickCount64();
    long long ret = -1;
    for (;;) {
        DWORD sent = 0;
        if (WSASendTo(sl.s, wb, (DWORD)n, &sent, 0, m->msg_name, m->msg_namelen, NULL, NULL) == 0) {
            ret = (long long)sent;
            break;
        }
        if (WSAGetLastError() != WSAEWOULDBLOCK) { ret = fail(); break; }
        if (nonblock) { errno = EAGAIN; ret = -1; break; }
        if (wait_ready(sl.s, POLLWRNORM, sl.snd_timeo_ms, t0) < 0) { ret = -1; break; }
    }
    if (wb != stack_wb) free(wb);
    return ret;
}
int d1n_setsockopt(int fd, int level, int opt, const void* v, socklen_t l) {
    SOCKET s = get(fd);
    if (s == INVALID_SOCKET) return fail();
    DWORD ms;
    struct linger lg;
    if (level == SOL_SOCKET && (opt == SO_SNDTIMEO || opt == SO_RCVTIMEO) && l == sizeof(struct timeval)) {
        const struct timeval* tv = v; // Winsock wants milliseconds
        ms = (DWORD)(tv->tv_sec * 1000 + tv->tv_usec / 1000);
        pthread_mutex_lock(&tab_lock);
        if (d1n_is_net_fd(fd)) {
            if (opt == SO_SNDTIMEO) socks[fd - D1W_SOCK_BASE].snd_timeo_ms = (int)ms;
            else socks[fd - D1W_SOCK_BASE].rcv_timeo_ms = (int)ms;
        }
        pthread_mutex_unlock(&tab_lock);
        v = &ms; l = sizeof ms;
    } else if (level == SOL_SOCKET && opt == SO_LINGER && l == 8) {
        lg.l_onoff = (u_short)((const int*)v)[0]; lg.l_linger = (u_short)((const int*)v)[1];
        v = &lg; l = sizeof lg;
    }
    return setsockopt(s, level, opt, v, l) ? fail() : 0;
}
int d1n_getsockopt(int fd, int level, int opt, void* v, socklen_t* l) {
    SOCKET s = get(fd);
    if (s == INVALID_SOCKET) return fail();
    int n = l ? (int)*l : 0;
    if (getsockopt(s, level, opt, v, &n)) return fail();
    if (l) *l = (socklen_t)n;
    if (level == SOL_SOCKET && opt == SO_ERROR && n == 4) *(int*)v = map_err(*(int*)v);
    return 0;
}
int d1n_shutdown(int fd, int how) {
    SOCKET s = get(fd);
    return s == INVALID_SOCKET || shutdown(s, how) ? fail() : 0;
}
int d1n_getsockname(int fd, struct sockaddr* a, socklen_t* l) {
    SOCKET s = get(fd);
    int n = (int)*l;
    if (s == INVALID_SOCKET || getsockname(s, a, &n)) return fail();
    *l = (socklen_t)n;
    return 0;
}
int d1n_getpeername(int fd, struct sockaddr* a, socklen_t* l) {
    SOCKET s = get(fd);
    int n = (int)*l;
    if (s == INVALID_SOCKET || getpeername(s, a, &n)) return fail();
    *l = (socklen_t)n;
    return 0;
}

int d1n_epoll_create(int flags) {
    pthread_mutex_lock(&ep_lock);
    for (int i = 0; i < EP_MAX; i++)
        if (!eps[i].used) { eps[i].used = 1; eps[i].n = 0; pthread_mutex_unlock(&ep_lock); return D1W_EP_BASE + i; }
    pthread_mutex_unlock(&ep_lock);
    errno = EMFILE;
    return -1;
}
int d1n_epoll_ctl(int ep, int op, int fd, struct epoll_event* ev) {
    if (ep < D1W_EP_BASE || ep >= D1W_EP_BASE + EP_MAX || !eps[ep - D1W_EP_BASE].used) { errno = EBADF; return -1; }
    int r = 0;
    pthread_mutex_lock(&ep_lock);
    typeof(eps[0])* e = &eps[ep - D1W_EP_BASE];
    int at = -1;
    for (int i = 0; i < e->n; i++) if (e->it[i].fd == fd) at = i;
    if (op == EPOLL_CTL_ADD) {
        if (at >= 0) { errno = EEXIST; r = -1; }
        else if (e->n >= EP_ITEMS) { errno = ENOMEM; r = -1; }
        else {
            e->it[e->n].fd = fd;
            e->it[e->n].ev = ev ? ev->events : 0;
            e->it[e->n].data = ev ? ev->data.u64 : (uint64_t)(unsigned int)fd;
            e->n++;
        }
    } else if (at < 0) { errno = ENOENT; r = -1; }
    else if (op == EPOLL_CTL_MOD) {
        e->it[at].ev = ev ? ev->events : 0;
        if (ev) e->it[at].data = ev->data.u64;
    } else {
        e->it[at] = e->it[--e->n];
    }
    pthread_mutex_unlock(&ep_lock);
    return r;
}
int d1n_epoll_wait(int ep, struct epoll_event* out, int max, int timeout_ms) {
    if (ep < D1W_EP_BASE || ep >= D1W_EP_BASE + EP_MAX || !eps[ep - D1W_EP_BASE].used) { errno = EBADF; return -1; }
    WSAPOLLFD p[EP_ITEMS];
    uint64_t datas[EP_ITEMS];
    int n = 0;
    pthread_mutex_lock(&ep_lock);
    typeof(eps[0])* e = &eps[ep - D1W_EP_BASE];
    for (int i = 0; i < e->n; i++) {
        SOCKET s = get(e->it[i].fd);
        if (s == INVALID_SOCKET) continue;
        p[n].fd = s; p[n].revents = 0;
        p[n].events = (short)(((e->it[i].ev & EPOLLIN) ? POLLRDNORM : 0) | ((e->it[i].ev & EPOLLOUT) ? POLLWRNORM : 0));
        datas[n++] = e->it[i].data;
    }
    pthread_mutex_unlock(&ep_lock);
    if (!n) { if (timeout_ms > 0) Sleep((DWORD)timeout_ms); return 0; }
    int r = WSAPoll(p, n, timeout_ms);
    if (r < 0) return fail();
    int k = 0;
    for (int i = 0; i < n && k < max; i++) {
        if (!p[i].revents) continue;
        uint32_t ev = 0;
        if (p[i].revents & (POLLRDNORM | POLLRDBAND)) ev |= EPOLLIN;
        if (p[i].revents & POLLWRNORM) ev |= EPOLLOUT;
        if (p[i].revents & POLLERR) ev |= EPOLLERR;
        if (p[i].revents & POLLHUP) ev |= EPOLLHUP;
        out[k].events = ev;
        out[k].data.u64 = datas[i];
        k++;
    }
    return k;
}
#endif
