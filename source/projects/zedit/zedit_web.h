// zedit_web: the editor's HTTP server, on spore. No Max or Python dependency,
// so test-server and the tests run the same code as the external.
//
// The page and its assets are public. Every /api route runs Python and needs
// the token, except /api/login, which trades a one-time code for it. The code
// is only in the address from zedit_web_url().
#ifndef ZEDIT_WEB_H
#define ZEDIT_WEB_H

typedef struct zedit_web zedit_web;

// Run `code` on the server thread, as one interactive statement if `repl`.
// Returns its output, freed by the caller with free(), or NULL.
typedef char* (*zedit_web_exec)(void* ctx, const char* code, int repl);

// Listen on a free loopback port, serving files from `root`. Returns NULL and
// sets errno on failure.
zedit_web* zedit_web_new(const char* root, zedit_web_exec exec, void* ctx);
void zedit_web_free(zedit_web* w);

// The page's address with a new login code, which replaces the previous one.
// It works once, within ZEDIT_LOGIN_SECONDS. NULL if no code could be made.
// The string is valid until the next call. Call from one thread.
const char* zedit_web_url(zedit_web* w);

// Serve on the calling thread until zedit_web_stop(), which any thread or
// signal handler may call. Returns 0, or -1 on error.
int zedit_web_run(zedit_web* w);
void zedit_web_stop(zedit_web* w);

// Or serve on a new thread. Returns 0, or an errno value.
int zedit_web_start(zedit_web* w);

// Stop a server started with zedit_web_start() and free it. While code still
// runs, `interrupt` is called with the exec context about every 50 ms. After
// `timeout_ms` the thread is abandoned: it frees the server itself once the
// code returns, and the exec context must stay valid. Returns 0, or 1 if
// abandoned.
int zedit_web_close(zedit_web* w, void (*interrupt)(void* ctx), int timeout_ms);

#endif
