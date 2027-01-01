#include "zedit_web.h"

#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "spore.h"
#include "spore_json.h"

#define JSON_TYPE "application/json"

#ifndef ZEDIT_LOGIN_SECONDS
#define ZEDIT_LOGIN_SECONDS 120
#endif

#define KEY_LEN 64 // hex digits of 32 random bytes

struct zedit_web {
    spore_server* srv;
    char* root;
    zedit_web_exec exec;
    void* ctx;
    char token[KEY_LEN + 1];
    char url[128];

    pthread_mutex_t lock;   // guards the fields below
    pthread_cond_t changed;
    char code[KEY_LEN + 1]; // empty once used
    time_t code_expires;    // CLOCK_MONOTONIC
    int done;               // the thread has left zedit_web_run()
    int abandoned;          // the thread frees the server

    pthread_t thread;
    atomic_int closing;     // start no more code
};

static int random_key(char key[KEY_LEN + 1])
{
    unsigned char bytes[KEY_LEN / 2];
    if (spore_random(bytes, sizeof bytes))
        return -1;
    for (size_t i = 0; i < sizeof bytes; i++)
        snprintf(key + 2 * i, 3, "%02x", bytes[i]);
    return 0;
}

static time_t now_seconds(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec;
}

static void reply_error(spore_resp* resp, int status, const char* msg)
{
    spore_buf b = {0};
    spore_buf_puts(&b, "{\"error\":");
    spore_json_str(&b, msg, strlen(msg));
    spore_buf_puts(&b, "}\n");
    spore_reply(resp, status, JSON_TYPE, b.ptr, b.len);
    spore_buf_free(&b);
}

// Use up the login code if `code` matches it, in constant time.
static int take_code(zedit_web* w, const char* code, size_t len)
{
    unsigned char diff = 0;

    if (len != KEY_LEN)
        return 0;
    pthread_mutex_lock(&w->lock);
    int ok = w->code[0] && now_seconds() < w->code_expires;
    for (size_t i = 0; ok && i < KEY_LEN; i++)
        diff |= (unsigned char)(code[i] ^ w->code[i]);
    ok = ok && diff == 0;
    if (ok)
        w->code[0] = 0;
    pthread_mutex_unlock(&w->lock);
    return ok;
}

static void on_login(spore_req* req, spore_resp* resp, void* ud)
{
    zedit_web* w = ud;
    spore_json doc = {0};
    const spore_jnode* code = NULL;
    char body[KEY_LEN + 16];

    if (spore_json_parse(&doc, req->body, req->body_len) == 0)
        code = spore_json_get(&doc, spore_json_root(&doc), "code");

    if (code && code->type == SPORE_JSTR && take_code(w, code->str, code->len)) {
        int n = snprintf(body, sizeof body, "{\"token\":\"%s\"}\n", w->token);
        spore_set_header(resp, "Cache-Control", "no-store");
        spore_reply(resp, 200, JSON_TYPE, body, (size_t)n);
    } else {
        reply_error(resp, 403, "login code is wrong, used or expired");
    }
    spore_json_free(&doc);
}

static void run_code(zedit_web* w, spore_req* req, spore_resp* resp, int repl,
                     const char* result)
{
    spore_json doc = {0};
    const spore_jnode* code = NULL;

    if (spore_json_parse(&doc, req->body, req->body_len) == 0)
        code = spore_json_get(&doc, spore_json_root(&doc), "content");

    if (atomic_load(&w->closing)) {
        reply_error(resp, 503, "server is stopping");
    } else if (code == NULL || code->type != SPORE_JSTR) {
        reply_error(resp, 400, "expected a JSON object with a \"content\" string");
    } else {
        char* output = w->exec(w->ctx, code->str, repl);
        spore_buf b = {0};
        spore_buf_printf(&b, "{\"result\":\"%s\",\"output\":", result);
        spore_json_str(&b, output ? output : "", output ? strlen(output) : 0);
        spore_buf_puts(&b, "}\n");
        if (b.err)
            reply_error(resp, 500, "out of memory");
        else
            spore_reply(resp, 200, JSON_TYPE, b.ptr, b.len);
        spore_buf_free(&b);
        free(output);
    }
    spore_json_free(&doc);
}

static void on_save(spore_req* req, spore_resp* resp, void* w)
{
    run_code(w, req, resp, 0, "OK SAVED");
}

static void on_run(spore_req* req, spore_resp* resp, void* w)
{
    run_code(w, req, resp, 0, "OK");
}

static void on_repl(spore_req* req, spore_resp* resp, void* w)
{
    run_code(w, req, resp, 1, "OK");
}

static void on_file(spore_req* req, spore_resp* resp, void* w)
{
    spore_serve_dir(req, resp, ((zedit_web*)w)->root);
}

zedit_web* zedit_web_new(const char* root, zedit_web_exec exec, void* ctx)
{
    zedit_web* w = calloc(1, sizeof *w);
    if (w == NULL)
        return NULL;
    pthread_mutex_init(&w->lock, NULL);
    pthread_cond_init(&w->changed, NULL);
    w->exec = exec;
    w->ctx = ctx;
    w->root = strdup(root);
    if (w->root && random_key(w->token) == 0)
        w->srv = spore_new(&(spore_config){.token = w->token});

    if (w->srv == NULL
        || spore_route_public(w->srv, "POST", "/api/login", on_login, w)
        || spore_route(w->srv, "POST", "/api/code/save", on_save, w)
        || spore_route(w->srv, "POST", "/api/code/run", on_run, w)
        || spore_route(w->srv, "POST", "/api/repl/send", on_repl, w)
        || spore_route_public(w->srv, "GET", "/*", on_file, w)) {
        int e = errno;
        zedit_web_free(w);
        errno = e;
        return NULL;
    }
    return w;
}

void zedit_web_free(zedit_web* w)
{
    if (w == NULL)
        return;
    if (w->srv)
        spore_free(w->srv);
    pthread_cond_destroy(&w->changed);
    pthread_mutex_destroy(&w->lock);
    free(w->root);
    free(w);
}

const char* zedit_web_url(zedit_web* w)
{
    char code[KEY_LEN + 1];

    if (random_key(code))
        return NULL;
    pthread_mutex_lock(&w->lock);
    memcpy(w->code, code, sizeof code);
    w->code_expires = now_seconds() + ZEDIT_LOGIN_SECONDS;
    pthread_mutex_unlock(&w->lock);

    // Not "localhost": browsers may try ::1 first, where another program could
    // listen on the same port and serve a page that reads the fragment.
    snprintf(w->url, sizeof w->url, "http://127.0.0.1:%u/#code=%s",
             spore_port(w->srv), code);
    return w->url;
}

int zedit_web_run(zedit_web* w) { return spore_run(w->srv); }

void zedit_web_stop(zedit_web* w)
{
    atomic_store(&w->closing, 1);
    spore_stop(w->srv);
}

static void* serve(void* ud)
{
    zedit_web* w = ud;

    zedit_web_run(w);
    pthread_mutex_lock(&w->lock);
    int abandoned = w->abandoned;
    w->done = 1;
    pthread_cond_signal(&w->changed);
    pthread_mutex_unlock(&w->lock);
    if (abandoned)
        zedit_web_free(w);
    return NULL;
}

int zedit_web_start(zedit_web* w)
{
    return pthread_create(&w->thread, NULL, serve, w);
}

int zedit_web_close(zedit_web* w, void (*interrupt)(void* ctx), int timeout_ms)
{
    pthread_t thread = w->thread; // w may be gone once abandoned

    zedit_web_stop(w);
    pthread_mutex_lock(&w->lock);
    for (int waited = 0; !w->done && waited < timeout_ms; waited += 50) {
        struct timespec until;
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_nsec += 50 * 1000000L;
        until.tv_sec += until.tv_nsec / 1000000000L;
        until.tv_nsec %= 1000000000L;
        if (pthread_cond_timedwait(&w->changed, &w->lock, &until) == ETIMEDOUT && !w->done) {
            pthread_mutex_unlock(&w->lock); // the code may be about to finish
            interrupt(w->ctx);
            pthread_mutex_lock(&w->lock);
        }
    }
    int abandoned = w->abandoned = !w->done;
    pthread_mutex_unlock(&w->lock);

    if (abandoned) {
        pthread_detach(thread);
        return 1;
    }
    pthread_join(thread, NULL);
    zedit_web_free(w);
    return 0;
}
