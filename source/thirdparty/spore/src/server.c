/* Event loop, connections, responses and the local-only access policy.
 * SPDX-License-Identifier: MIT */
#include "port.h"

#include "internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef SPORE__UNIX_SOCKETS
#include <sys/stat.h>
#include <sys/un.h>
#endif

#define IN_INITIAL 4096
#define DRAIN_MS 2000
#define HUP_RETRY_MS 10       /* see SPORE__HUP_REPEATS in spore_poll() */
#define ACCEPT_BACKOFF_MS 100 /* listener unpolled after EMFILE and friends */

enum { RS_NEW, RS_STREAM, RS_DONE };

struct spore_resp {
    spore__mutex mu;
    spore_server *srv; /* NULL once the loop has let go */
    int refs;          /* loop + handler */
    int state;
    int closed;
    int head_only;
    int minor;
    int keep_alive;
    int chunked;
    size_t max_pending; /* 0: unbounded */
    int status;         /* of the queued head, 0 before */
    uint64_t sent;      /* bytes written to the socket */
    size_t drain_at;    /* arm drain_armed at this many queued bytes */
    int drain_armed;
    spore_buf hdrs; /* extra header lines, CRLF-terminated */
    spore_buf out;  /* bytes queued for the socket */
    size_t off;     /* bytes of `out` already sent */
};

typedef struct {
    spore__sock fd;
    char *in;
    size_t in_len, in_cap;
    size_t scan;       /* blank-line search offset */
    long head_len;     /* > 0 once the current head passed checks */
    size_t need;       /* head_len + Content-Length */
    const char *base;  /* `in` when the head was parsed */
    spore_req req;
    int draining;      /* write side shut, discarding input until EOF */
    int eof;           /* peer shut its write side: no more input */
    int hup_wait;      /* hung up and not writable: retry on a timer */
    int64_t t_start;   /* first byte of the pending request, 0 if none */
    int64_t t_active;  /* last I/O */
    int64_t t_sent;    /* output pending and unsent since then; 0 if none */
    spore_resp *resp;
    spore__upgrade_hooks up; /* set once upgraded: input goes to up.on_data */
    size_t up_max;           /* input buffer bound after the upgrade */
    int drained;             /* output queue emptied after drain_armed */
    int chunked;             /* body is chunked; `need` is 0 until decoded */
    spore__chunked ck;
    /* access log: method then target, copied when the head parsed */
    int logging;
    spore_buf lg;
    size_t lg_mlen;
    const char *why;
    int64_t t_req;
} conn;

typedef struct {
    char *method;
    char *pattern;
    size_t plen;
    int prefix;
    int open; /* served without the token */
    spore_handler fn;
    void *ud;
} route;

struct spore_server {
    spore_config cfg;
    char *token;
    char *unix_path;
    char **origins, **hosts; /* what cfg.origins and cfg.hosts point to */
    spore__sock lfd;
    spore__sock wake[2];
    spore__atomic wake_pending;
    spore__atomic stop;
    uint16_t port;
    route *routes;
    size_t n_routes;
    conn **conns;
    size_t n_conns;
    spore__pollfd *pfds;
    conn *dispatching; /* connection whose handler is running */
    int shutting;      /* spore_shutdown() is draining connections */
    int64_t accept_at; /* listener unpolled until then */
};

/* Set while a thread runs spore_poll(); lets responses skip the wake-up
 * write when completed on the loop thread itself. */
static SPORE__THREAD_LOCAL spore_server *tl_loop;

static void wake(spore_server *s) {
    if (tl_loop == s) return;
    if (!spore__atomic_exchange(&s->wake_pending, 1))
        spore__wake_send(s->wake);
}

static void remove_unix(spore_server *s) {
#ifdef SPORE__UNIX_SOCKETS
    if (s->unix_path) unlink(s->unix_path);
#else
    (void)s;
#endif
}

/* ---- responses -------------------------------------------------------- */

static const char *reason(int status) {
    switch (status) {
    case 200: return "OK";
    case 201: return "Created";
    case 204: return "No Content";
    case 206: return "Partial Content";
    case 301: return "Moved Permanently";
    case 304: return "Not Modified";
    case 400: return "Bad Request";
    case 401: return "Unauthorized";
    case 403: return "Forbidden";
    case 404: return "Not Found";
    case 405: return "Method Not Allowed";
    case 408: return "Request Timeout";
    case 413: return "Content Too Large";
    case 415: return "Unsupported Media Type";
    case 416: return "Range Not Satisfiable";
    case 431: return "Request Header Fields Too Large";
    case 500: return "Internal Server Error";
    case 501: return "Not Implemented";
    case 503: return "Service Unavailable";
    case 505: return "HTTP Version Not Supported";
    default: return "";
    }
}

/* IMF-fixdate (RFC 9110 5.6.7); strftime's %a and %b follow the locale. */
static void http_date(char out[32]) {
    static const char *const wd[] = {"Sun", "Mon", "Tue", "Wed",
                                     "Thu", "Fri", "Sat"};
    static const char *const mo[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                     "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    time_t t = time(NULL);
    struct tm tm;
    spore__gmtime(t, &tm);
    snprintf(out, 32, "%s, %02d %s %04d %02d:%02d:%02d GMT", wd[tm.tm_wday],
             tm.tm_mday, mo[tm.tm_mon], tm.tm_year + 1900, tm.tm_hour,
             tm.tm_min, tm.tm_sec);
}

/* clen < 0 starts a streamed body. Caller holds r->mu. */
static void write_head(spore_resp *r, int status, const char *ctype,
                       long long clen) {
    char date[32];
    http_date(date);
    r->status = status;
    spore_buf *o = &r->out;
    spore_buf_printf(o, "HTTP/1.1 %d %s\r\nDate: %s\r\n", status,
                     reason(status), date);
    if (ctype) spore_buf_printf(o, "Content-Type: %s\r\n", ctype);
    if (status == 204 || status == 304) {
        /* no body, no length */
    } else if (clen >= 0) {
        spore_buf_printf(o, "Content-Length: %lld\r\n", clen);
    } else if (r->minor >= 1) {
        spore_buf_puts(o, "Transfer-Encoding: chunked\r\n");
        r->chunked = 1;
    } else {
        r->keep_alive = 0;
    }
    if (!r->keep_alive) spore_buf_puts(o, "Connection: close\r\n");
    spore_buf_add(o, r->hdrs.ptr, r->hdrs.len);
    spore_buf_puts(o, "\r\n");
}

static void release(spore_resp *r) {
    spore__lock(&r->mu);
    int n = --r->refs;
    spore__unlock(&r->mu);
    if (n) return;
    spore__mutex_destroy(&r->mu);
    spore_buf_free(&r->hdrs);
    spore_buf_free(&r->out);
    free(r);
}

void spore__resp_retain(spore_resp *r) {
    spore__lock(&r->mu);
    r->refs++;
    spore__unlock(&r->mu);
}

void spore__resp_release(spore_resp *r) { release(r); }

/* Caller holds r->mu; drops the handler's reference. */
static void finish(spore_resp *r) {
    if (r->state == RS_STREAM && r->chunked && !r->head_only && !r->closed)
        spore_buf_puts(&r->out, "0\r\n\r\n");
    r->state = RS_DONE;
    if (r->srv) wake(r->srv);
    spore__unlock(&r->mu);
    release(r);
}

static int valid_header(const char *s, int name) {
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '\r' || c == '\n' || c == 0x7f || (c < 0x20 && c != '\t'))
            return 0;
        if (name && (c == ':' || c <= ' ')) return 0;
    }
    return 1;
}

int spore_set_header(spore_resp *r, const char *name, const char *value) {
    if (!*name || !valid_header(name, 1) || !valid_header(value, 0))
        return -1;
    spore__lock(&r->mu);
    int ok = r->state == RS_NEW && !r->closed;
    if (ok) spore_buf_printf(&r->hdrs, "%s: %s\r\n", name, value);
    spore__unlock(&r->mu);
    return ok ? 0 : -1;
}

int spore_reply(spore_resp *r, int status, const char *ctype,
                const void *body, size_t len) {
    spore__lock(&r->mu);
    if (r->state == RS_DONE) {
        spore__unlock(&r->mu);
        return -1;
    }
    int ok = r->state == RS_NEW && !r->closed;
    if (ok) {
        write_head(r, status, ctype, (long long)len);
        if (!r->head_only && status != 204 && status != 304)
            spore_buf_add(&r->out, body, len);
        ok = !r->out.err;
    }
    finish(r);
    return ok ? 0 : -1;
}

int spore_begin(spore_resp *r, int status, const char *ctype) {
    spore__lock(&r->mu);
    int ok = r->state == RS_NEW && !r->closed;
    if (ok) {
        write_head(r, status, ctype, -1);
        r->state = RS_STREAM;
        if (r->srv) wake(r->srv);
    }
    spore__unlock(&r->mu);
    return ok ? 0 : -1;
}

/* Caller holds r->mu. A client that stops reading must not make `out`
 * grow without bound: past the cap, treat it as gone. */
static int overflow(spore_resp *r, size_t add) {
    if (!r->max_pending || r->out.len - r->off + add <= r->max_pending)
        return 0;
    r->closed = 1;
    if (r->srv) wake(r->srv);
    return 1;
}

/* Caller holds r->mu. */
static void arm_drain(spore_resp *r) {
    if (r->drain_at && r->out.len - r->off >= r->drain_at) r->drain_armed = 1;
}

int spore_write(spore_resp *r, const void *data, size_t len) {
    spore__lock(&r->mu);
    int ok = r->state == RS_STREAM && !r->closed && !r->out.err &&
             !overflow(r, r->head_only ? 0 : len);
    if (ok && len && !r->head_only) {
        if (r->chunked) spore_buf_printf(&r->out, "%zx\r\n", len);
        spore_buf_add(&r->out, data, len);
        if (r->chunked) spore_buf_puts(&r->out, "\r\n");
        arm_drain(r);
        if (r->srv) wake(r->srv);
    }
    spore__unlock(&r->mu);
    return ok ? 0 : -1;
}

int spore_sse(spore_resp *r, const char *event, const char *data,
              size_t len) {
    if (event && (strchr(event, '\n') || strchr(event, '\r'))) return -1;
    spore_buf b = {0};
    if (event) spore_buf_printf(&b, "event: %s\n", event);
    for (size_t i = 0;;) {
        size_t j = i;
        while (j < len && data[j] != '\n' && data[j] != '\r') j++;
        spore_buf_puts(&b, "data: ");
        spore_buf_add(&b, data + i, j - i);
        spore_buf_puts(&b, "\n");
        if (j >= len) break;
        if (data[j] == '\r' && j + 1 < len && data[j + 1] == '\n') j++;
        i = j + 1;
    }
    spore_buf_puts(&b, "\n");
    int rc = b.err ? -1 : spore_write(r, b.ptr, b.len);
    spore_buf_free(&b);
    return rc;
}

int spore_end(spore_resp *r) {
    spore__lock(&r->mu);
    if (r->state == RS_DONE) {
        spore__unlock(&r->mu);
        return -1;
    }
    int ok = r->state == RS_STREAM && !r->closed;
    if (r->state == RS_NEW && !r->closed) /* never begun: do not hang */
        write_head(r, 500, NULL, 0);
    finish(r);
    return ok ? 0 : -1;
}

int spore__write2(spore_resp *r, const void *a, size_t alen, const void *b,
                  size_t blen, int end) {
    spore__lock(&r->mu);
    int ok = r->state == RS_STREAM && !r->closed && !r->out.err &&
             !overflow(r, r->head_only ? 0 : alen + blen);
    if (ok && !r->head_only) {
        if (r->chunked) spore_buf_printf(&r->out, "%zx\r\n", alen + blen);
        spore_buf_add(&r->out, a, alen);
        spore_buf_add(&r->out, b, blen);
        if (r->chunked) spore_buf_puts(&r->out, "\r\n");
        arm_drain(r);
        if (r->srv) wake(r->srv);
    }
    if (end && r->state != RS_DONE) {
        finish(r); /* unlocks and drops the handler's reference */
        return ok ? 0 : -1;
    }
    spore__unlock(&r->mu);
    return ok ? 0 : -1;
}

size_t spore__pending(spore_resp *r) {
    spore__lock(&r->mu);
    size_t n = r->out.len - r->off;
    spore__unlock(&r->mu);
    return n;
}

void spore__resp_take(spore_resp *r, spore_buf *dst) {
    spore__lock(&r->mu);
    if (r->out.len > r->off)
        spore_buf_add(dst, r->out.ptr + r->off, r->out.len - r->off);
    r->off = r->out.len = 0;
    spore__unlock(&r->mu);
}

int spore_closed(spore_resp *r) {
    spore__lock(&r->mu);
    int c = r->closed;
    spore__unlock(&r->mu);
    return c;
}

static spore_resp *resp_new(spore_server *s, const spore_req *req, int keep) {
    spore_resp *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    spore__mutex_init(&r->mu);
    r->srv = s;
    r->refs = 2;
    r->minor = req ? req->minor : 1;
    r->head_only = req && spore_str_eq(req->method, "HEAD");
    r->keep_alive = keep;
    r->max_pending = s ? s->cfg.max_pending : 0;
    if (req) {
        spore_str o = spore_header_get(req, "Origin");
        if (o.ptr && spore__origin_allowed(o, s->cfg.origins,
                                           !s->cfg.origins_only))
            spore_buf_printf(&r->hdrs,
                             "Access-Control-Allow-Origin: %.*s\r\n"
                             "Vary: Origin\r\n",
                             (int)o.len, o.ptr);
    }
    return r;
}

spore_resp *spore__resp_detached(void) {
    spore_resp *r = resp_new(NULL, NULL, 0);
    if (r) r->state = RS_STREAM;
    return r;
}

int spore__upgrade(spore_resp *r, const char *extra,
                   const spore__upgrade_hooks *hooks, size_t max_in) {
    spore_server *s = r->srv; /* written only by the loop thread */
    if (!s || tl_loop != s || !s->dispatching || s->dispatching->resp != r)
        return -1;
    spore__lock(&r->mu);
    int ok = r->state == RS_NEW && !r->closed;
    if (ok) {
        spore_buf_puts(&r->out, "HTTP/1.1 101 Switching Protocols\r\n");
        r->status = 101;
        r->drain_at = hooks->drain_at;
        spore_buf_add(&r->out, r->hdrs.ptr, r->hdrs.len);
        if (extra) spore_buf_puts(&r->out, extra);
        spore_buf_puts(&r->out, "\r\n");
        r->state = RS_STREAM;
        r->chunked = 0;
        r->keep_alive = 0;
        r->head_only = 0;
    }
    spore__unlock(&r->mu);
    if (!ok) return -1;
    s->dispatching->up = *hooks;
    s->dispatching->up_max = max_in;
    return 0;
}

/* ---- connections ------------------------------------------------------ */

/* Start the access-log record of the request just parsed (req NULL if it
 * did not parse). The spans are copied: the input buffer moves later. */
static void log_begin(spore_server *s, conn *c, const spore_req *req,
                      const char *why, int64_t now) {
    if (!s->cfg.log) return;
    c->logging = 1;
    c->lg.len = 0;
    c->lg_mlen = req ? req->method.len : 0;
    if (req) {
        spore_buf_add(&c->lg, req->method.ptr, req->method.len);
        spore_buf_add(&c->lg, req->target.ptr, req->target.len);
    }
    c->why = why;
    c->t_req = now;
}

/* The loop gives up its reference; the handler may still hold one. */
static void detach(spore_server *s, conn *c, int closed) {
    spore_resp *r = c->resp;
    if (!r) return;
    spore__lock(&r->mu);
    r->srv = NULL;
    if (closed) r->closed = 1;
    spore_access a = {.status = r->status, .bytes = r->sent,
                      .aborted = r->state != RS_DONE || r->off < r->out.len,
                      .reason = c->why};
    spore__unlock(&r->mu);
    release(r);
    c->resp = NULL;
    if (!c->logging) return;
    c->logging = 0;
    if (!c->lg.err) {
        a.method = (spore_str){c->lg.ptr, c->lg_mlen};
        a.target = (spore_str){c->lg.ptr + c->lg_mlen, c->lg.len - c->lg_mlen};
    }
    a.ms = spore__now_ms() - c->t_req;
    s->cfg.log(&a, s->cfg.log_ud);
}

static void conn_free(spore_server *s, conn *c) {
    detach(s, c, 1);
    if (c->up.on_close) c->up.on_close(c->up.ctx);
    spore__sock_close(c->fd);
    free(c->in);
    spore_buf_free(&c->lg);
    free(c);
}

static void conn_close(spore_server *s, size_t i) {
    conn_free(s, s->conns[i]);
    s->conns[i] = s->conns[--s->n_conns];
}

static void start_drain(conn *c, int64_t now) {
    spore__sock_shut_write(c->fd);
    c->draining = 1;
    c->in_len = 0;
    c->t_active = now;
}

/* Loop-generated reply. keep == 0 closes the connection afterwards. */
static int simple_reply(spore_server *s, conn *c, const spore_req *req,
                        int status, int keep, const char *extra) {
    spore_resp *r = resp_new(s, req, keep);
    if (!r) return -1;
    c->resp = r;
    if (extra) spore_buf_puts(&r->hdrs, extra);
    const char *msg = reason(status);
    char body[64];
    int n = snprintf(body, sizeof body, "%d %s\n", status, msg);
    return spore_reply(r, status, "text/plain", body, (size_t)n);
}

static int ct_equal(const char *a, size_t alen, const char *b, size_t blen) {
    unsigned char d = alen != blen;
    size_t n = alen < blen ? alen : blen;
    for (size_t i = 0; i < n; i++) d |= (unsigned char)(a[i] ^ b[i]);
    return d == 0;
}

/* Browsers cannot set Authorization on a WebSocket; OpenAI's convention
 * carries the key as the subprotocol "openai-insecure-api-key.<key>". */
static int protocol_token(spore_str list, const char *tok, size_t tl) {
    static const char pfx[] = "openai-insecure-api-key.";
    size_t pl = sizeof pfx - 1;
    const char *p = list.ptr, *end = list.ptr + list.len;
    while (p && p < end) {
        while (p < end && (*p == ' ' || *p == '\t' || *p == ',')) p++;
        const char *e = p;
        while (e < end && *e != ',' && *e != ' ' && *e != '\t') e++;
        if ((size_t)(e - p) > pl && memcmp(p, pfx, pl) == 0 &&
            ct_equal(p + pl, (size_t)(e - p) - pl, tok, tl))
            return 1;
        p = e;
    }
    return 0;
}

/* A browser request from another site that carries no Origin: a no-cors
 * load such as <img> or <script>. Top-level and frame navigations by GET
 * pass, so links to the local UI still work (Fetch Metadata's resource
 * isolation policy). Non-browser clients send no Sec-Fetch-Site. */
static int cross_site_load(const spore_req *req) {
    if (!spore__ieq(spore_header_get(req, "Sec-Fetch-Site"), "cross-site"))
        return 0;
    spore_str dest = spore_header_get(req, "Sec-Fetch-Dest");
    int nav = spore__ieq(spore_header_get(req, "Sec-Fetch-Mode"), "navigate") &&
              (spore_str_eq(req->method, "GET") ||
               spore_str_eq(req->method, "HEAD")) &&
              !spore__ieq(dest, "object") && !spore__ieq(dest, "embed");
    return !nav;
}

static int keep_alive(spore_server *s, const spore_req *req) {
    return !s->shutting && req->minor >= 1 &&
           !spore__has_token(spore_header_get(req, "Connection"), "close");
}

static int path_matches(const route *rt, spore_str path) {
    if (!rt->prefix) return spore_str_eq(path, rt->pattern);
    return path.len >= rt->plen && memcmp(path.ptr, rt->pattern, rt->plen) == 0;
}

/* The first route that matches path and method, or NULL. Sets *path_hit
 * (may be NULL) if the path of any route up to it matches. */
static const route *find_route(const spore_server *s, const spore_req *req,
                               int *path_hit) {
    for (size_t i = 0; i < s->n_routes; i++) {
        const route *rt = &s->routes[i];
        if (!path_matches(rt, req->path)) continue;
        if (path_hit) *path_hit = 1;
        if (!rt->method || spore_str_eq(req->method, rt->method) ||
            (!strcmp(rt->method, "GET") && spore_str_eq(req->method, "HEAD")))
            return rt;
    }
    return NULL;
}

/* Access policy and framing. Returns 0 to dispatch, 1 if a reply was
 * queued, or an error status to send before closing; c->why names the
 * check that answered. */
static int check(spore_server *s, conn *c, spore_req *req, size_t *clen,
                 int *chunked) {
    int check_host = !s->unix_path || s->cfg.hosts;
    spore_str host = {0}, origin = {0}, cl = {0}, te = {0};
    int n_host = 0, n_cl = 0, n_te = 0;
    for (size_t i = 0; i < req->n_headers; i++) {
        spore_header *h = &req->headers[i];
        if (spore__ieq(h->name, "Host")) host = h->value, n_host++;
        else if (spore__ieq(h->name, "Origin")) origin = h->value;
        else if (spore__ieq(h->name, "Content-Length")) cl = h->value, n_cl++;
        else if (spore__ieq(h->name, "Transfer-Encoding")) te = h->value, n_te++;
    }
    c->why = "host";
    if (n_host > 1 || (req->minor >= 1 && n_host == 0)) return 400;
    /* DNS rebinding: a hostile page reaches loopback under its own name. */
    if (check_host && n_host && !spore__host_allowed(host, s->cfg.hosts))
        return 403;
    c->why = "origin";
    if (origin.ptr && !spore__origin_allowed(origin, s->cfg.origins,
                                             !s->cfg.origins_only))
        return 403;
    if (!origin.ptr && cross_site_load(req)) return 403;

    /* Only "chunked" alone; with Content-Length too the framing is
     * ambiguous (RFC 9112 6.1), and HTTP/1.0 has no chunked coding. */
    c->why = "framing";
    if (n_te && (n_te > 1 || n_cl || req->minor < 1)) return 400;
    if (n_te && !spore__ieq(te, "chunked")) return 501;
    *chunked = n_te;
    if (n_cl > 1) return 400;
    size_t n = 0;
    int big = 0; /* past max_body; n stops growing so it cannot wrap */
    for (size_t i = 0; i < cl.len; i++) {
        if (cl.ptr[i] < '0' || cl.ptr[i] > '9') return 400;
        if (!big && (n > (SIZE_MAX - 9) / 10 ||
                     (n = n * 10 + (size_t)(cl.ptr[i] - '0')) > s->cfg.max_body))
            big = 1;
    }
    if (n_cl && !cl.len) return 400;
    c->why = "size";
    if (big) return 413;
    *clen = n;
    c->why = NULL;

    /* A reply sent before an unread body closes: the body is not skipped. */
    int keep = keep_alive(s, req) && !n && !n_te;

    spore_str acrm = spore_header_get(req, "Access-Control-Request-Method");
    if (origin.ptr && acrm.ptr && spore_str_eq(req->method, "OPTIONS")) {
        spore_buf h = {0};
        spore_str acrh = spore_header_get(req, "Access-Control-Request-Headers");
        spore_buf_printf(&h,
                         "Access-Control-Allow-Methods: %.*s\r\n"
                         "Access-Control-Max-Age: 600\r\n",
                         (int)acrm.len, acrm.ptr);
        if (acrh.len)
            spore_buf_printf(&h, "Access-Control-Allow-Headers: %.*s\r\n",
                             (int)acrh.len, acrh.ptr);
        c->why = "preflight";
        int rc = h.err ? -1 : simple_reply(s, c, req, 204, keep, h.ptr);
        spore_buf_free(&h);
        return rc < 0 ? 500 : 1;
    }

    const route *rt = s->token ? find_route(s, req, NULL) : NULL;
    if (s->token && !(rt && rt->open)) {
        spore_str a = spore_header_get(req, "Authorization");
        size_t tl = strlen(s->token);
        int ok = a.len >= 7 && spore__ieq((spore_str){a.ptr, 7}, "Bearer ") &&
                 ct_equal(a.ptr + 7, a.len - 7, s->token, tl);
        if (!ok)
            ok = protocol_token(spore_header_get(req, "Sec-WebSocket-Protocol"),
                                s->token, tl);
        if (!ok) {
            c->why = "token";
            if (simple_reply(s, c, req, 401, keep,
                             "WWW-Authenticate: Bearer\r\n") < 0)
                return 500;
            return 1;
        }
    }
    return 0;
}

static void dispatch(spore_server *s, conn *c, spore_req *req) {
    int keep = keep_alive(s, req);
    int path_hit = 0;
    const route *rt = find_route(s, req, &path_hit);
    if (rt) {
        req->tail = rt->prefix ? (spore_str){req->path.ptr + rt->plen,
                                             req->path.len - rt->plen}
                               : (spore_str){NULL, 0};
        spore_resp *r = resp_new(s, req, keep);
        if (!r) {
            c->why = "memory";
            simple_reply(s, c, NULL, 500, 0, NULL);
            return;
        }
        c->resp = r;
        s->dispatching = c;
        rt->fn(req, r, rt->ud);
        s->dispatching = NULL;
        return;
    }
    c->why = "route";
    if (!path_hit) {
        simple_reply(s, c, req, 404, keep, NULL);
        return;
    }
    /* 405 must list the methods the path has (RFC 9110 15.5.6). */
    spore_buf allow = {0};
    spore_buf_puts(&allow, "Allow:");
    for (size_t i = 0; i < s->n_routes && !allow.err; i++) {
        const route *other = &s->routes[i]; /* each has a method: NULL would match */
        if (!path_matches(other, req->path)) continue;
        for (int head = 0; head <= !strcmp(other->method, "GET"); head++) {
            const char *m = head ? "HEAD" : other->method;
            spore_str listed = {allow.ptr + 6, allow.len - 6};
            if (!spore__has_token(listed, m))
                spore_buf_printf(&allow, "%s %s", allow.len > 6 ? "," : "", m);
        }
    }
    spore_buf_puts(&allow, "\r\n");
    simple_reply(s, c, req, 405, keep, allow.err ? NULL : allow.ptr);
    spore_buf_free(&allow);
}

/* Returns 1 when the response is complete and flushed, 0 if pending,
 * -1 on a socket error. */
static int flush(conn *c, int64_t now, int idle_ms) {
    spore_resp *r = c->resp;
    int rc = 0;
    spore__lock(&r->mu);
    while (r->off < r->out.len) {
        ptrdiff_t n = spore__sock_send(c->fd, r->out.ptr + r->off,
                                       r->out.len - r->off);
        if (n > 0) {
            r->off += (size_t)n;
            r->sent += (uint64_t)n;
            c->t_active = now;
            c->t_sent = now;
        } else {
            int e = n < 0 ? spore__sock_error() : SPORE__SOCK_FATAL;
            if (e == SPORE__SOCK_RETRY) continue;
            if (e != SPORE__SOCK_AGAIN) rc = -1;
            break;
        }
    }
    if (r->off < r->out.len && !c->t_sent) c->t_sent = now; /* stall starts */
    if (r->off == r->out.len) {
        c->t_sent = 0;
        r->off = r->out.len = 0;
        if (r->drain_armed) r->drain_armed = 0, c->drained = 1;
    } else if (r->off > 65536 && r->off > r->out.len / 2) {
        memmove(r->out.ptr, r->out.ptr + r->off, r->out.len - r->off);
        r->out.len -= r->off;
        r->off = 0;
    }
    if (r->out.err || r->closed) rc = -1; /* closed: overflow() */
    if (c->t_sent && now - c->t_sent > idle_ms) rc = -1; /* peer stopped reading */
    if (!rc && r->state == RS_DONE && !r->out.len) rc = 1;
    spore__unlock(&r->mu);
    return rc;
}

static int want_write(conn *c) {
    if (!c->resp) return 0;
    spore__lock(&c->resp->mu);
    int w = c->resp->out.len > c->resp->off;
    spore__unlock(&c->resp->mu);
    return w;
}

static size_t in_limit(spore_server *s, conn *c) {
    if (c->draining) return IN_INITIAL;
    if (c->up.on_data) return c->up_max;
    if (!c->head_len) return s->cfg.max_header + 1;
    /* Chunked: decoded body plus at most one undecoded line. */
    if (c->chunked && !c->need)
        return (size_t)c->head_len + c->ck.out + s->cfg.max_header + 2;
    return c->need + 1;
}

static int grow_in(conn *c, size_t cap) {
    if (cap <= c->in_cap) return 0;
    char *p = realloc(c->in, cap);
    if (!p) return -1;
    c->in = p;
    c->in_cap = cap;
    return 0;
}

/* Returns -1 when the connection should close. */
static int conn_read(spore_server *s, conn *c, int64_t now) {
    for (;;) {
        if (c->draining) c->in_len = 0;
        if (c->in_len == c->in_cap) {
            size_t lim = in_limit(s, c);
            if (c->in_cap >= lim) return 0; /* full; wait for dispatch */
            size_t cap = c->in_cap * 2 < lim ? c->in_cap * 2 : lim;
            if (grow_in(c, cap)) return -1;
        }
        ptrdiff_t n = spore__sock_recv(c->fd, c->in + c->in_len,
                                       c->in_cap - c->in_len);
        if (n > 0) {
            if (!c->in_len && !c->t_start && !c->resp) c->t_start = now;
            c->in_len += (size_t)n;
            c->t_active = now;
            continue;
        }
        if (n == 0) { /* half-close: answer what was sent, then close */
            if (c->up.on_data) return -1;
            c->eof = 1;
            return 0;
        }
        int e = spore__sock_error();
        if (e == SPORE__SOCK_RETRY) continue;
        return e == SPORE__SOCK_AGAIN ? 0 : -1;
    }
}

/* Upgraded connection: flush, hand input to the hook, flush its replies. */
static int serve_upgraded(spore_server *s, conn *c, int64_t now) {
    for (int pass = 0; pass < 2; pass++) {
        int rc = flush(c, now, s->cfg.idle_ms);
        if (rc < 0) return -1;
        if (rc == 1) { /* protocol finished: close after the last byte */
            detach(s, c, 0);
            start_drain(c, now);
            return 0;
        }
        if (c->drained) {
            c->drained = 0;
            if (c->up.on_drain) c->up.on_drain(c->up.ctx);
        }
        if (pass || !c->in_len) return 0;
        long n = c->up.on_data(c->up.ctx, c->in, c->in_len);
        if (n < 0) return -1;
        memmove(c->in, c->in + n, c->in_len - (size_t)n);
        c->in_len -= (size_t)n;
    }
    return 0;
}

/* The input buffer moved since the head was parsed: re-point the spans. */
static void reparse(spore_server *s, conn *c) {
    size_t scan = 0;
    spore__parse_head(c->in, c->in_len, s->cfg.max_header, &scan, &c->req);
    c->base = c->in;
}

static void reset_request(conn *c) {
    c->head_len = 0;
    c->need = 0;
    c->scan = 0;
    c->chunked = 0;
    memset(&c->ck, 0, sizeof c->ck);
}

static int conn_service(spore_server *s, conn *c, int64_t now) {
    for (;;) {
        if (c->up.on_data && c->resp) {
            int rc = serve_upgraded(s, c, now);
            return c->eof ? -1 : rc;
        }
        if (c->resp) {
            int rc = flush(c, now, s->cfg.idle_ms);
            if (rc < 0) return -1;
            if (rc == 0) return 0;
            int keep = c->resp->keep_alive && !s->shutting;
            detach(s, c, 0);
            if (!keep) {
                start_drain(c, now);
                return 0;
            }
            c->t_start = c->in_len ? now : 0;
            if (c->in_cap > 65536 && c->in_len < IN_INITIAL) {
                char *p = realloc(c->in, IN_INITIAL);
                if (p) c->in = p, c->in_cap = IN_INITIAL;
            }
            continue;
        }
        if (c->draining)
            return c->eof || now - c->t_active > DRAIN_MS ? -1 : 0;

        spore_req *req = &c->req;
        if (!c->head_len) {
            if (!c->in_len) break;
            long h = spore__parse_head(c->in, c->in_len, s->cfg.max_header,
                                       &c->scan, req);
            if (h == 0) break;
            log_begin(s, c, h < 0 ? NULL : req, h < 0 ? "parse" : NULL, now);
            size_t clen = 0;
            int chunked = 0;
            int st = h < 0 ? (int)-h : check(s, c, req, &clen, &chunked);
            if (st == 1) { /* reply queued; a body forces close + drain */
                size_t used = clen || chunked ? c->in_len : (size_t)h;
                memmove(c->in, c->in + used, c->in_len - used);
                c->in_len -= used;
                c->scan = 0;
                continue;
            }
            if (st) {
                if (simple_reply(s, c, h < 0 ? NULL : req, st, 0, NULL) < 0)
                    return -1;
                continue;
            }
            c->head_len = h;
            c->chunked = chunked;
            c->need = chunked ? 0 : (size_t)h + clen;
            /* Before grow_in(): its realloc leaves `req` pointing at freed memory. */
            int expect = spore__ieq(spore_header_get(req, "Expect"), "100-continue");
            c->base = c->in;
            if (!chunked && grow_in(c, c->need + 1)) return -1;
            if (expect && (chunked ? c->in_len == (size_t)h : c->in_len < c->need)) {
                static const char cont[] = "HTTP/1.1 100 Continue\r\n\r\n";
                if (spore__sock_send(c->fd, cont, sizeof cont - 1) !=
                    (ptrdiff_t)(sizeof cont - 1))
                    return -1;
            }
        }
        if (c->chunked && !c->need) {
            size_t len = c->in_len - (size_t)c->head_len;
            int rc = spore__dechunk(&c->ck, c->in + c->head_len, &len,
                                    s->cfg.max_body, s->cfg.max_header);
            c->in_len = (size_t)c->head_len + len;
            if (rc == 0) break;
            if (c->base != c->in) reparse(s, c);
            if (rc < 0) {
                c->why = rc == -413 ? "size" : "framing";
                if (simple_reply(s, c, req, -rc, 0, NULL) < 0) return -1;
                reset_request(c);
                continue;
            }
            c->need = (size_t)c->head_len + c->ck.out;
            if (grow_in(c, c->need + 1)) return -1;
        }
        if (c->in_len < c->need) break;

        if (c->base != c->in) reparse(s, c);
        req->body = c->in + c->head_len;
        req->body_len = c->need - (size_t)c->head_len;
        char saved = c->in[c->need];
        c->in[c->need] = '\0';
        dispatch(s, c, req);
        c->in[c->need] = saved;

        memmove(c->in, c->in + c->need, c->in_len - c->need);
        c->in_len -= c->need;
        reset_request(c);
    }
    if (!c->resp && !c->draining) {
        if (c->eof) return -1; /* no further request can arrive */
        if (s->shutting && !c->t_start) return -1; /* idle */
        if (c->t_start && now - c->t_start > s->cfg.request_ms) {
            log_begin(s, c, NULL, "timeout", now);
            if (simple_reply(s, c, NULL, 408, 0, NULL) < 0) return -1;
            return conn_service(s, c, now);
        }
        if (!c->t_start && now - c->t_active > s->cfg.idle_ms) return -1;
    }
    return 0;
}

/* in6addr_loopback needs an extra import library on some Windows SDKs. */
static struct in6_addr loopback6(void) {
    struct in6_addr a;
    memset(&a, 0, sizeof a);
    a.s6_addr[15] = 1;
    return a;
}

static int peer_allowed(spore_server *s, spore__sock fd,
                        const struct sockaddr_storage *ss) {
    if (s->unix_path) {
#if !defined(SPORE__UNIX_SOCKETS)
        (void)fd;
        return 0; /* spore_new() refuses unix_path */
#elif defined(SO_PEERCRED)
        struct ucred cr;
        socklen_t len = sizeof cr;
        if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cr, &len) < 0) return 0;
        return cr.uid == geteuid();
#else
        uid_t uid;
        gid_t gid;
        if (getpeereid(fd, &uid, &gid) < 0) return 0;
        return uid == geteuid();
#endif
    }
    if (ss->ss_family == AF_INET) {
        const struct sockaddr_in *a = (const struct sockaddr_in *)ss;
        return (ntohl(a->sin_addr.s_addr) >> 24) == 127;
    }
    if (ss->ss_family == AF_INET6) {
        const struct sockaddr_in6 *a = (const struct sockaddr_in6 *)ss;
        struct in6_addr lo = loopback6();
        return memcmp(&a->sin6_addr, &lo, sizeof lo) == 0;
    }
    return 0;
}

/* Register an accepted socket. Returns 0, or -1 (the caller closes fd). */
static int add_conn(spore_server *s, spore__sock fd, int64_t now) {
    if (spore__sock_setup(fd) < 0) return -1;
    if (!s->unix_path) spore__sock_enable(fd, IPPROTO_TCP, TCP_NODELAY);
    spore__sock_no_sigpipe(fd);
    conn *c = calloc(1, sizeof *c);
    size_t cap = s->cfg.max_header + 1 < IN_INITIAL ? s->cfg.max_header + 1
                                                     : IN_INITIAL;
    if (!c || !(c->in = malloc(cap))) {
        free(c);
        return -1;
    }
    c->in_cap = cap;
    c->fd = fd;
    c->t_active = now;
    s->conns[s->n_conns++] = c;
    return 0;
}

static void accept_all(spore_server *s, int64_t now) {
    while (s->n_conns < s->cfg.max_conns) {
        struct sockaddr_storage ss;
        socklen_t sl = sizeof ss;
        spore__sock fd = accept(s->lfd, (struct sockaddr *)&ss, &sl);
        if (fd == SPORE__NO_SOCK) {
            int e = spore__sock_error();
            if (e == SPORE__SOCK_RETRY || spore__accept_aborted()) continue;
            /* Out of descriptors or memory: the listener stays readable,
             * so polling it again at once would spin. */
            if (e != SPORE__SOCK_AGAIN)
                s->accept_at = now + ACCEPT_BACKOFF_MS;
            return;
        }
        if (!peer_allowed(s, fd, &ss) || add_conn(s, fd, now) < 0)
            spore__sock_close(fd);
    }
}

int spore__adopt(spore_server *s, int fd) {
    if (s->n_conns >= s->cfg.max_conns) return -1;
    return add_conn(s, fd, spore__now_ms());
}

/* When conn_service() would next act on a timeout, or INT64_MAX. */
static int64_t deadline(spore_server *s, conn *c) {
    if (c->draining) return c->t_active + DRAIN_MS + 1;
    if (c->resp) return c->t_sent ? c->t_sent + s->cfg.idle_ms + 1 : INT64_MAX;
    if (c->t_start) return c->t_start + s->cfg.request_ms + 1;
    return c->t_active + s->cfg.idle_ms + 1;
}

int spore_poll(spore_server *s, int timeout_ms) {
    tl_loop = s;
    size_t n = 2;
    int64_t next = INT64_MAX;
    s->pfds[0] = (spore__pollfd){s->wake[0], POLLIN, 0};
    int64_t now = spore__now_ms();
    int polled = s->n_conns < s->cfg.max_conns && now >= s->accept_at;
    s->pfds[1] = (spore__pollfd){polled ? s->lfd : SPORE__NO_SOCK, POLLIN, 0};
    if (!polled && s->accept_at > now) next = s->accept_at;
    for (size_t i = 0; i < s->n_conns; i++) {
        conn *c = s->conns[i];
        short ev = 0;
        if (!c->eof && (c->in_len < c->in_cap || c->in_cap < in_limit(s, c)))
            ev |= POLLIN;
        if (want_write(c)) ev |= POLLOUT;
        int64_t d = deadline(s, c);
        spore__sock fd = c->fd;
        if (SPORE__HUP_REPEATS && !(ev & POLLIN) && (!ev || c->hup_wait)) {
            /* Polling a hung-up socket would return at once: skip it, and
             * with output blocked, let conn_service() retry the send. */
            fd = SPORE__NO_SOCK;
            if (ev && now + HUP_RETRY_MS < d) d = now + HUP_RETRY_MS;
        }
        s->pfds[n++] = (spore__pollfd){fd, ev, 0};
        if (d < next) next = d;
    }
    if (next != INT64_MAX) {
        int64_t wait = next - now;
        if (wait < 0) wait = 0;
        if (timeout_ms < 0 || wait < timeout_ms) timeout_ms = (int)wait;
    }
    if (spore__poll(s->pfds, n, timeout_ms) < 0) {
        tl_loop = NULL;
        return -1;
    }
    now = spore__now_ms();
    if (s->pfds[0].revents & POLLIN) {
        /* Drain before clearing: the reverse order can swallow a byte
         * written after the clear, leaving wake_pending stuck at 1. */
        spore__wake_drain(s->wake);
        spore__atomic_store(&s->wake_pending, 0);
    }
    /* Reverse order: conn_close() moves the last connection into slot i. */
    for (size_t i = s->n_conns; i-- > 0;) {
        conn *c = s->conns[i];
        short re = s->pfds[2 + i].revents;
        /* POLLHUP is a half-close on macOS, a full close on Linux. Read to
         * EOF first: closing with unread input sends RST, which can destroy
         * the reply. Once input is not polled (EOF seen, or buffer full), a
         * POLLHUP closes. Linux reports it then; macOS does not. Windows
         * reports it for a half-close too: there, only send() tells. */
        int hup = (re & POLLHUP) && !(s->pfds[2 + i].events & POLLIN);
        c->hup_wait = hup && !(re & POLLOUT);
        if (SPORE__HUP_REPEATS && hup) re &= ~POLLHUP, hup = 0;
        if ((re & POLLERR) || hup ||
            ((re & (POLLIN | POLLHUP)) && conn_read(s, c, now) < 0)) {
            conn_close(s, i);
            continue;
        }
        if (conn_service(s, c, now) < 0) conn_close(s, i);
    }
    if (s->pfds[1].revents & POLLIN) accept_all(s, now);
    tl_loop = NULL;
    return 0;
}

int spore_run(spore_server *s) {
    while (!spore__atomic_load(&s->stop))
        if (spore_poll(s, -1) < 0) return -1;
    spore__atomic_store(&s->stop, 0);
    return 0;
}

void spore_stop(spore_server *s) {
    spore__atomic_store(&s->stop, 1);
    spore__wake_send(s->wake);
}

int spore_shutdown(spore_server *s, int timeout_ms) {
    int64_t end = spore__now_ms() + (timeout_ms > 0 ? timeout_ms : 0);
    if (s->lfd != SPORE__NO_SOCK) { /* new clients are refused, not queued */
        spore__sock_close(s->lfd);
        s->lfd = SPORE__NO_SOCK;
        remove_unix(s);
    }
    s->shutting = 1;
    for (size_t i = 0; i < s->n_conns; i++) {
        conn *c = s->conns[i];
        if (c->up.on_shutdown && c->resp) c->up.on_shutdown(c->up.ctx);
    }
    /* The first pass closes idle connections. */
    int64_t left = 0;
    while (!spore__atomic_load(&s->stop) && spore_poll(s, (int)left) == 0 &&
           s->n_conns && (left = end - spore__now_ms()) > 0) {
    }
    spore__atomic_store(&s->stop, 0);
    return s->n_conns ? 1 : 0;
}

/* ---- setup ------------------------------------------------------------ */

static int add_route(spore_server *s, const char *method, const char *pattern,
                     spore_handler fn, void *ud, int open) {
    route *rs = realloc(s->routes, (s->n_routes + 1) * sizeof *rs);
    if (!rs) return -1;
    s->routes = rs;
    route *r = &rs[s->n_routes];
    memset(r, 0, sizeof *r);
    size_t plen = strlen(pattern);
    r->prefix = plen && pattern[plen - 1] == '*';
    r->plen = plen - (size_t)r->prefix;
    r->pattern = malloc(r->plen + 1);
    if (r->pattern) {
        memcpy(r->pattern, pattern, r->plen);
        r->pattern[r->plen] = '\0';
    }
    r->method = method ? strdup(method) : NULL;
    if (!r->pattern || (method && !r->method)) {
        free(r->pattern);
        free(r->method);
        return -1;
    }
    r->fn = fn;
    r->ud = ud;
    r->open = open;
    s->n_routes++;
    return 0;
}

int spore_route(spore_server *s, const char *method, const char *pattern,
                spore_handler fn, void *ud) {
    return add_route(s, method, pattern, fn, ud, 0);
}

int spore_route_public(spore_server *s, const char *method,
                       const char *pattern, spore_handler fn, void *ud) {
    return add_route(s, method, pattern, fn, ud, 1);
}

void spore__unroute(spore_server *s, void *ud) {
    size_t n = 0;
    for (size_t i = 0; i < s->n_routes; i++) {
        if (s->routes[i].ud == ud) {
            free(s->routes[i].method);
            free(s->routes[i].pattern);
        } else {
            s->routes[n++] = s->routes[i];
        }
    }
    s->n_routes = n;
}

static spore__sock listen_tcp(spore_server *s) {
    int fam = s->cfg.ipv6 ? AF_INET6 : AF_INET;
    spore__sock fd = socket(fam, SOCK_STREAM, 0);
    if (fd == SPORE__NO_SOCK) {
        spore__sock_save_error();
        return SPORE__NO_SOCK;
    }
    spore__sock_prepare_bind(fd);
    struct sockaddr_storage ss;
    memset(&ss, 0, sizeof ss);
    socklen_t sl;
    if (fam == AF_INET6) {
        spore__sock_enable(fd, IPPROTO_IPV6, IPV6_V6ONLY);
        struct sockaddr_in6 *a = (struct sockaddr_in6 *)&ss;
        a->sin6_family = AF_INET6;
        a->sin6_addr = loopback6();
        a->sin6_port = htons(s->cfg.port);
        sl = sizeof *a;
    } else {
        struct sockaddr_in *a = (struct sockaddr_in *)&ss;
        a->sin_family = AF_INET;
        a->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a->sin_port = htons(s->cfg.port);
        sl = sizeof *a;
    }
    if (bind(fd, (struct sockaddr *)&ss, sl) < 0 ||
        getsockname(fd, (struct sockaddr *)&ss, &sl) < 0) {
        spore__sock_discard(fd);
        return SPORE__NO_SOCK;
    }
    s->port = ntohs(fam == AF_INET6 ? ((struct sockaddr_in6 *)&ss)->sin6_port
                                    : ((struct sockaddr_in *)&ss)->sin_port);
    return fd;
}

#ifdef SPORE__UNIX_SOCKETS
static spore__sock listen_unix(spore_server *s) {
    struct sockaddr_un a;
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    if (strlen(s->unix_path) >= sizeof a.sun_path) {
        errno = ENAMETOOLONG;
        return SPORE__NO_SOCK;
    }
    strcpy(a.sun_path, s->unix_path);
    spore__sock fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == SPORE__NO_SOCK) return SPORE__NO_SOCK;
    struct stat st;
    if (lstat(s->unix_path, &st) == 0 && S_ISSOCK(st.st_mode)) {
        /* Replace a stale socket from an earlier run, not a live server's. */
        if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0) {
            spore__sock_close(fd);
            errno = EADDRINUSE;
            return SPORE__NO_SOCK;
        }
        if (errno == ECONNREFUSED) unlink(s->unix_path);
        spore__sock_close(fd);
        fd = socket(AF_UNIX, SOCK_STREAM, 0);
        if (fd == SPORE__NO_SOCK) return SPORE__NO_SOCK;
    }
    if (bind(fd, (struct sockaddr *)&a, sizeof a) < 0 ||
        chmod(s->unix_path, 0600) < 0) {
        spore__sock_discard(fd);
        return SPORE__NO_SOCK;
    }
    return fd;
}
#else
static spore__sock listen_unix(spore_server *s) {
    (void)s;
    errno = ENOTSUP;
    return SPORE__NO_SOCK;
}
#endif

/* Copy a NULL-terminated list into one allocation: pointers, then strings. */
static char **copy_list(const char *const *list) {
    size_t n = 0, bytes = 0;
    for (; list[n]; n++) bytes += strlen(list[n]) + 1;
    char **copy = malloc((n + 1) * sizeof *copy + bytes);
    if (!copy) return NULL;
    char *p = (char *)(copy + n + 1);
    for (size_t i = 0; i < n; i++) {
        size_t len = strlen(list[i]) + 1;
        copy[i] = memcpy(p, list[i], len);
        p += len;
    }
    copy[n] = NULL;
    return copy;
}

spore_server *spore_new(const spore_config *cfg) {
    spore_server *s = calloc(1, sizeof *s);
    if (!s) return NULL;
    if (spore__net_init() < 0) {
        free(s);
        return NULL;
    }
    s->lfd = s->wake[0] = s->wake[1] = SPORE__NO_SOCK;
    if (cfg) s->cfg = *cfg;
    spore_config *c = &s->cfg;
    if (!c->max_conns) c->max_conns = 64;
    if (!c->max_header) c->max_header = 8192;
    if (!c->max_body) c->max_body = 8u << 20;
    if (!c->idle_ms) c->idle_ms = 30000;
    if (!c->request_ms) c->request_ms = 30000;
    if (!c->max_pending) c->max_pending = 16u << 20;
    if ((c->token && !(s->token = strdup(c->token))) ||
        (c->unix_path && !(s->unix_path = strdup(c->unix_path))) ||
        (c->origins && !(s->origins = copy_list(c->origins))) ||
        (c->hosts && !(s->hosts = copy_list(c->hosts))))
        goto fail;
    c->origins = (const char *const *)s->origins;
    c->hosts = (const char *const *)s->hosts;
    s->conns = calloc(c->max_conns, sizeof *s->conns);
    s->pfds = calloc(c->max_conns + 2, sizeof *s->pfds);
    if (!s->conns || !s->pfds || spore__wake_open(s->wake) < 0) goto fail;
    s->lfd = s->unix_path ? listen_unix(s) : listen_tcp(s);
    if (s->lfd == SPORE__NO_SOCK) goto fail;
    if (listen(s->lfd, 128) < 0 || spore__sock_setup(s->lfd) < 0) {
        spore__sock_save_error();
        goto fail;
    }
    return s;
fail:;
    int e = errno;
    spore_free(s);
    errno = e;
    return NULL;
}

void spore_free(spore_server *s) {
    if (!s) return;
    for (size_t i = 0; i < s->n_conns; i++) conn_free(s, s->conns[i]);
    if (s->lfd != SPORE__NO_SOCK) {
        spore__sock_close(s->lfd);
        remove_unix(s);
    }
    spore__wake_close(s->wake);
    for (size_t i = 0; i < s->n_routes; i++) {
        free(s->routes[i].method);
        free(s->routes[i].pattern);
    }
    free(s->routes);
    free(s->conns);
    free(s->pfds);
    free(s->token);
    free(s->unix_path);
    free(s->origins);
    free(s->hosts);
    free(s);
    spore__net_done();
}

uint16_t spore_port(const spore_server *s) { return s->port; }

int spore_random(void *buf, size_t len) { return spore__random(buf, len); }
