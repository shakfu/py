/* Platform layer for server.c and ws.c: sockets, polling, wake-up, locks,
 * atomics and time. Include it first: it sets feature-test macros.
 * SPDX-License-Identifier: MIT */
#ifndef SPORE_PORT_H
#define SPORE_PORT_H

#ifdef _WIN32

#define _CRT_SECURE_NO_WARNINGS  /* strcpy */
#define _CRT_NONSTDC_NO_WARNINGS /* strdup */
#define _CRT_RAND_S              /* rand_s */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- sockets ---------------------------------------------------------- */

typedef SOCKET spore__sock;
#define SPORE__NO_SOCK INVALID_SOCKET

/* Reference-counted by Winsock: one done() per successful init(). */
static inline int spore__net_init(void) {
    WSADATA d;
    if (!WSAStartup(MAKEWORD(2, 2), &d)) return 0;
    errno = EIO;
    return -1;
}
static inline void spore__net_done(void) { WSACleanup(); }

enum { SPORE__SOCK_FATAL, SPORE__SOCK_AGAIN, SPORE__SOCK_RETRY };
static inline int spore__sock_error(void) {
    int e = WSAGetLastError();
    if (e == WSAEINTR) return SPORE__SOCK_RETRY;
    return e == WSAEWOULDBLOCK ? SPORE__SOCK_AGAIN : SPORE__SOCK_FATAL;
}

static inline int spore__accept_aborted(void) {
    int e = WSAGetLastError();
    return e == WSAECONNRESET || e == WSAECONNABORTED;
}

/* Winsock leaves errno alone, but spore.h promises it to callers. */
static inline void spore__sock_save_error(void) {
    switch (WSAGetLastError()) {
    case WSAEADDRINUSE: errno = EADDRINUSE; break;
    case WSAEACCES: errno = EACCES; break;
    case WSAEADDRNOTAVAIL: errno = EADDRNOTAVAIL; break;
    case WSAEAFNOSUPPORT: errno = EAFNOSUPPORT; break;
    case WSAEMFILE: errno = EMFILE; break;
    case WSAENOBUFS: errno = ENOBUFS; break;
    case WSAEINVAL: errno = EINVAL; break;
    default: errno = EIO;
    }
}

static inline void spore__sock_close(spore__sock s) { closesocket(s); }

static inline void spore__sock_discard(spore__sock s) {
    spore__sock_save_error();
    closesocket(s);
}

static inline void spore__sock_shut_write(spore__sock s) {
    shutdown(s, SD_SEND);
}

static inline int spore__sock_setup(spore__sock s) {
    u_long on = 1;
    if (ioctlsocket(s, FIONBIO, &on)) return -1;
    SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, 0);
    return 0;
}

static inline void spore__sock_enable(spore__sock s, int level, int opt) {
    int one = 1;
    setsockopt(s, level, opt, (const char *)&one, sizeof one);
}

/* SO_REUSEADDR would let another process bind the same port and receive
 * our connections. */
static inline void spore__sock_prepare_bind(spore__sock s) {
    spore__sock_enable(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE);
}

static inline void spore__sock_no_sigpipe(spore__sock s) { (void)s; }

/* Winsock accepts one large non-blocking send whole, whatever SO_SNDBUF is.
 * Small sends keep the queue in spore, where stall timeouts see it. */
#define SPORE__SEND_MAX 65536
static inline ptrdiff_t spore__sock_send(spore__sock s, const void *p,
                                         size_t n) {
    return send(s, p, n > SPORE__SEND_MAX ? SPORE__SEND_MAX : (int)n, 0);
}

static inline ptrdiff_t spore__sock_recv(spore__sock s, void *p, size_t n) {
    return recv(s, p, n > INT_MAX ? INT_MAX : (int)n, 0);
}

/* ---- polling and wake-up ---------------------------------------------- */

typedef WSAPOLLFD spore__pollfd;
#define SPORE__HUP_REPEATS 1

static inline int spore__poll(spore__pollfd *p, size_t n, int timeout_ms) {
    if (WSAPoll(p, (ULONG)n, timeout_ms) >= 0) return 0;
    if (WSAGetLastError() == WSAEINTR) return 0;
    spore__sock_save_error();
    return -1;
}

/* WSAPoll() takes only sockets and Winsock has no socketpair(): w[0] is a
 * UDP socket connected to itself, so no other socket can send to it. */
static inline int spore__wake_open(spore__sock w[2]) {
    struct sockaddr_in a = {0};
    int len = sizeof a;
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    w[0] = socket(AF_INET, SOCK_DGRAM, 0);
    if (w[0] != INVALID_SOCKET && !bind(w[0], (struct sockaddr *)&a, len) &&
        !getsockname(w[0], (struct sockaddr *)&a, &len) &&
        !connect(w[0], (struct sockaddr *)&a, len) &&
        !spore__sock_setup(w[0]))
        return 0;
    spore__sock_save_error();
    return -1;
}

static inline void spore__wake_send(spore__sock w[2]) { send(w[0], "", 1, 0); }

static inline void spore__wake_drain(spore__sock w[2]) {
    char tmp[64];
    while (recv(w[0], tmp, sizeof tmp, 0) > 0) {}
}

static inline void spore__wake_close(spore__sock w[2]) {
    if (w[0] != INVALID_SOCKET) closesocket(w[0]);
}

/* ---- threads and atomics ---------------------------------------------- */

#ifdef _MSC_VER
#define SPORE__THREAD_LOCAL __declspec(thread)
#else
#define SPORE__THREAD_LOCAL _Thread_local
#endif

typedef SRWLOCK spore__mutex;
static inline void spore__mutex_init(spore__mutex *m) { InitializeSRWLock(m); }
static inline void spore__mutex_destroy(spore__mutex *m) { (void)m; }
static inline void spore__lock(spore__mutex *m) { AcquireSRWLockExclusive(m); }
static inline void spore__unlock(spore__mutex *m) {
    ReleaseSRWLockExclusive(m);
}

/* MSVC has <stdatomic.h> in C only behind an experimental flag. */
typedef volatile LONG spore__atomic;
static inline void spore__atomic_init(spore__atomic *a, int v) { *a = v; }
static inline int spore__atomic_load(spore__atomic *a) {
    return InterlockedCompareExchange(a, 0, 0);
}
static inline void spore__atomic_store(spore__atomic *a, int v) {
    InterlockedExchange(a, v);
}
static inline int spore__atomic_exchange(spore__atomic *a, int v) {
    return InterlockedExchange(a, v);
}
static inline int spore__atomic_sub(spore__atomic *a, int v) {
    return InterlockedExchangeAdd(a, -v);
}
static inline int spore__atomic_cas(spore__atomic *a, int expected, int v) {
    return InterlockedCompareExchange(a, v, expected) == expected;
}

/* ---- time ------------------------------------------------------------- */

static inline int64_t spore__now_ms(void) { return (int64_t)GetTickCount64(); }

static inline void spore__gmtime(time_t t, struct tm *out) {
    gmtime_s(out, &t);
}

/* ---- random bytes ----------------------------------------------------- */

/* rand_s() is the system generator, from the C runtime: unlike
 * BCryptGenRandom() it adds no library to link. */
static inline int spore__random(void *buf, size_t len) {
    unsigned char *p = buf;
    while (len) {
        unsigned int v;
        size_t n = len < sizeof v ? len : sizeof v;
        if (rand_s(&v)) {
            errno = EIO;
            return -1;
        }
        memcpy(p, &v, n);
        p += n;
        len -= n;
    }
    return 0;
}

#else /* POSIX; each function is documented here */

#if defined(__linux__)
#define _GNU_SOURCE /* SO_PEERCRED */
#elif defined(__APPLE__)
#define _DARWIN_C_SOURCE
#else
#define _POSIX_C_SOURCE 200809L
#endif

#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

/* ---- sockets ---------------------------------------------------------- */

#define SPORE__UNIX_SOCKETS 1
typedef int spore__sock;
#define SPORE__NO_SOCK (-1)

/* Returns -1 with errno set. */
static inline int spore__net_init(void) { return 0; }
static inline void spore__net_done(void) {}

/* Class of the last socket error on this thread. */
enum { SPORE__SOCK_FATAL, SPORE__SOCK_AGAIN, SPORE__SOCK_RETRY };
static inline int spore__sock_error(void) {
    if (errno == EINTR) return SPORE__SOCK_RETRY;
    if (errno == EAGAIN || errno == EWOULDBLOCK) return SPORE__SOCK_AGAIN;
    return SPORE__SOCK_FATAL;
}

/* accept() failed only for the connection at hand. */
static inline int spore__accept_aborted(void) { return errno == ECONNABORTED; }

/* Make errno describe the socket call that just failed. */
static inline void spore__sock_save_error(void) {}

static inline void spore__sock_close(spore__sock s) { close(s); }

/* Close after a failed call: save_error(), then close without changing it. */
static inline void spore__sock_discard(spore__sock s) {
    int e = errno;
    close(s);
    errno = e;
}

static inline void spore__sock_shut_write(spore__sock s) {
    shutdown(s, SHUT_WR);
}

/* Non-blocking, and not inherited by child processes. */
static inline int spore__sock_setup(spore__sock s) {
    int fl = fcntl(s, F_GETFL);
    if (fl < 0 || fcntl(s, F_SETFL, fl | O_NONBLOCK) < 0) return -1;
    return fcntl(s, F_SETFD, FD_CLOEXEC);
}

static inline void spore__sock_enable(spore__sock s, int level, int opt) {
    int one = 1;
    setsockopt(s, level, opt, &one, sizeof one);
}

/* Before bind(): rebind a port that has connections in TIME_WAIT. */
static inline void spore__sock_prepare_bind(spore__sock s) {
    spore__sock_enable(s, SOL_SOCKET, SO_REUSEADDR);
}

/* A write to a closed peer must not raise SIGPIPE: MSG_NOSIGNAL per send,
 * or SO_NOSIGPIPE per socket. */
static inline void spore__sock_no_sigpipe(spore__sock s) {
#ifdef SO_NOSIGPIPE
    spore__sock_enable(s, SOL_SOCKET, SO_NOSIGPIPE);
#else
    (void)s;
#endif
}

static inline ptrdiff_t spore__sock_send(spore__sock s, const void *p,
                                         size_t n) {
#ifdef MSG_NOSIGNAL
    return send(s, p, n, MSG_NOSIGNAL);
#else
    return send(s, p, n, 0);
#endif
}

static inline ptrdiff_t spore__sock_recv(spore__sock s, void *p, size_t n) {
    return recv(s, p, n, 0);
}

/* ---- polling and wake-up ---------------------------------------------- */

typedef struct pollfd spore__pollfd;

/* Whether poll() reports POLLHUP again and again after a peer half-close,
 * even with no events requested. */
#define SPORE__HUP_REPEATS 0

/* Returns -1 on failure; an interrupted wait is not one. */
static inline int spore__poll(spore__pollfd *p, size_t n, int timeout_ms) {
    return poll(p, (nfds_t)n, timeout_ms) < 0 && errno != EINTR ? -1 : 0;
}

/* Poll w[0] for POLLIN. spore__wake_send() is safe from any thread. */
static inline int spore__wake_open(spore__sock w[2]) {
    if (pipe(w) < 0) return -1;
    return spore__sock_setup(w[0]) < 0 || spore__sock_setup(w[1]) < 0 ? -1 : 0;
}

static inline void spore__wake_send(spore__sock w[2]) {
    ssize_t n = write(w[1], "", 1);
    (void)n; /* a full pipe already guarantees a wake-up */
}

static inline void spore__wake_drain(spore__sock w[2]) {
    char tmp[64];
    while (read(w[0], tmp, sizeof tmp) > 0) {}
}

static inline void spore__wake_close(spore__sock w[2]) {
    if (w[0] >= 0) close(w[0]);
    if (w[1] >= 0) close(w[1]);
}

/* ---- threads and atomics ---------------------------------------------- */

#define SPORE__THREAD_LOCAL _Thread_local

typedef pthread_mutex_t spore__mutex;
static inline void spore__mutex_init(spore__mutex *m) {
    pthread_mutex_init(m, NULL);
}
static inline void spore__mutex_destroy(spore__mutex *m) {
    pthread_mutex_destroy(m);
}
static inline void spore__lock(spore__mutex *m) { pthread_mutex_lock(m); }
static inline void spore__unlock(spore__mutex *m) { pthread_mutex_unlock(m); }

typedef atomic_int spore__atomic;
static inline void spore__atomic_init(spore__atomic *a, int v) {
    atomic_init(a, v);
}
static inline int spore__atomic_load(spore__atomic *a) {
    return atomic_load(a);
}
static inline void spore__atomic_store(spore__atomic *a, int v) {
    atomic_store(a, v);
}
/* These two return the previous value. */
static inline int spore__atomic_exchange(spore__atomic *a, int v) {
    return atomic_exchange(a, v);
}
static inline int spore__atomic_sub(spore__atomic *a, int v) {
    return atomic_fetch_sub(a, v);
}
/* Set to `v` if equal to `expected`; returns whether it was. */
static inline int spore__atomic_cas(spore__atomic *a, int expected, int v) {
    return atomic_compare_exchange_strong(a, &expected, v);
}

/* ---- time ------------------------------------------------------------- */

static inline int64_t spore__now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

static inline void spore__gmtime(time_t t, struct tm *out) {
    gmtime_r(&t, out);
}

/* ---- random bytes ----------------------------------------------------- */

/* Fill `buf` from the system's secure generator, or return -1. */
static inline int spore__random(void *buf, size_t len) {
    unsigned char *p = buf;
    int fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return -1;
    while (len) {
        ssize_t n = read(fd, p, len);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) {
            int e = n ? errno : EIO;
            close(fd);
            errno = e;
            return -1;
        }
        p += n;
        len -= (size_t)n;
    }
    close(fd);
    return 0;
}

#endif /* _WIN32 */
#endif
