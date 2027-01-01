// SPDX-License-Identifier: MIT
// zedit_web.c running code through py.h, as in zedit.c: login codes and
// stopping the server under running code. Built by run.sh with
// ZEDIT_LOGIN_SECONDS=1.
#define PY_IMPLEMENTATION
#include "py.h"
#include "zedit_web.h"

#include <arpa/inet.h>
#include <pthread.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static int fails;
#define CHECK(c, msg) do { int ok_ = (c); fails += !ok_; printf("%s %s\n", ok_ ? "ok  " : "FAIL", msg); } while (0)

static char* run_code(void* py, const char* code, int repl)
{
    return repl ? py_exec_single_input_with_output(py, code) : py_exec_file_input_with_output(py, code);
}
static void interrupt(void* py) { py_interrupt(py); }

static double now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

struct request { int port; char path[32], token[80], body[256], reply[4096]; };

static void* post_request(void* arg)
{
    struct request* r = arg;
    char buf[1024];
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(r->port)};
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    r->reply[0] = 0;
    if (connect(fd, (struct sockaddr*)&addr, sizeof addr) == 0) {
        int n = snprintf(buf, sizeof buf,
                         "POST %s HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\nAuthorization: Bearer %s\r\n"
                         "Content-Length: %zu\r\n\r\n%s", r->path, r->token, strlen(r->body), r->body);
        write(fd, buf, n);
        size_t len = 0;
        ssize_t got;
        while (len < sizeof r->reply - 1 && (got = read(fd, r->reply + len, sizeof r->reply - 1 - len)) > 0)
            len += got;
        r->reply[len] = 0;
    }
    close(fd);
    return NULL;
}

static int login(const char* url, struct request* r)
{
    memset(r, 0, sizeof *r);
    sscanf(url, "http://127.0.0.1:%d/", &r->port);
    strcpy(r->path, "/api/login");
    snprintf(r->body, sizeof r->body, "{\"code\":\"%s\"}", strstr(url, "#code=") + 6);
    post_request(r);
    char* t = strstr(r->reply, "{\"token\":\"");
    if (t == NULL) return 0;
    snprintf(r->token, 65, "%s", t + 10);
    return 1;
}

// Start a server, run `code` on it, and close it meanwhile.
static int close_during(t_py* py, const char* code, int timeout_ms, double* took)
{
    struct request r;
    pthread_t client;
    zedit_web* w = zedit_web_new("/nonexistent", run_code, py);
    zedit_web_start(w);
    if (!login(zedit_web_url(w), &r)) return -1;
    strcpy(r.path, "/api/code/run");
    snprintf(r.body, sizeof r.body, "{\"content\":\"%s\"}", code);
    pthread_create(&client, NULL, post_request, &r);
    usleep(300000);
    double start = now();
    int res = zedit_web_close(w, interrupt, timeout_ms);
    *took = now() - start;
    pthread_join(client, NULL); // an abandoned server frees itself first
    return res;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    t_py* py = py_init(NULL);
    struct request r;
    double took;

    zedit_web* w = zedit_web_new("/nonexistent", run_code, py);
    CHECK(zedit_web_start(w) == 0, "server starts");
    char* url = strdup(zedit_web_url(w));
    CHECK(login(url, &r), "login code works");
    CHECK(!login(url, &r) && strstr(r.reply, " 403 "), "login code works once");
    free(url);
    url = strdup(zedit_web_url(w));
    const char* newer = zedit_web_url(w);
    CHECK(!login(url, &r) && login(newer, &r), "a new login code replaces the last");
    free(url);
    const char* late = zedit_web_url(w);
    usleep(2100000);
    CHECK(!login(late, &r) && strstr(r.reply, " 403 "), "login code expires");
    double start = now();
    CHECK(zedit_web_close(w, interrupt, 2000) == 0 && now() - start < 0.5, "idle server closes");

    CHECK(close_during(py, "1", 2000, &took) == 0, "server closes after code has run");
    CHECK(close_during(py, "while True: pass", 2000, &took) == 0 && took < 1, "endless loop is interrupted");
    CHECK(close_during(py, "import time\\ntime.sleep(2)", 500, &took) == 1 && took < 1, "blocked code is abandoned");

    // closing while this thread holds the GIL, as from a py message's outlet
    PyGILState_STATE gil = PyGILState_Ensure();
    PyThreadState* state = py_unlock();
    CHECK(close_during(py, "while True: pass", 2000, &took) == 0, "closes from inside a py message");
    py_relock(state);
    CHECK(PyGILState_Check(), "and keeps the GIL afterwards");
    PyGILState_Release(gil);

    char* out = run_code(py, "1 + 1", 1);
    CHECK(out && !strcmp(out, "2\n"), "python works afterwards");
    free(out);
    printf("%s\n", fails ? "FAILED" : "all passed");
    return fails != 0;
}
