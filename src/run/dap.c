#include "dap.h"
#include "os.h"
#include <pthread.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

enum { MOST = 64 << 20 }; // bytes in a message
typedef struct waiting { struct waiting *next; int seq, tag; dap_reply *reply; } waiting;

struct dap {
    dap_calls calls;
    void *owner;  // NULL: dropped
    int seq;
    waiting *asked;
    pthread_mutex_t lock;
    channel *out; // guarded by lock; NULL once it has ended
    char *in; size_t len, cap; // its thread: what came in and is not a whole message yet
};

typedef struct { dap *d; char text[]; } message;

static void end(dap *d) {
    for (waiting *w = d->asked, *next; w; w = next) { next = w->next; free(w); }
    pthread_mutex_destroy(&d->lock);
    free(d->in);
    free(d);
}
static int over(void *arg) {
    dap *d = arg;
    if (d->owner) d->calls.over(d->owner);
    end(d);
    return 0;
}

static int deliver(void *arg) {
    message *m = arg;
    dap *d = m->d;
    arena mem = { 0 };
    json *j = d->owner ? json_read(&mem, m->text) : NULL;
    const char *type = json_text(j, "type"), *name = json_text(j, "command");
    if (getenv("STMOD_TEST_DAP") && d->owner) fprintf(stderr, "[dap] < %.600s\n", m->text);
    if (!strcmp(type, "event")) d->calls.event(d->owner, json_text(j, "event"), json_get(j, "body"));
    else if (!strcmp(type, "request")) d->calls.asked(d->owner, name, json_get(j, "arguments"), json_number(j, "seq", 0));
    else if (!strcmp(type, "response")) {
        int seq = json_number(j, "request_seq", 0);
        waiting **at = &d->asked, *w;
        while (*at && (*at)->seq != seq) at = &(*at)->next;
        if ((w = *at)) {
            static const json none = { .type = J_OBJECT };
            const json *body = json_get(j, "body");
            const char *why = json_text(json_get(body, "error"), "format");
            *at = w->next;
            if (!*why) why = json_text(j, "message");
            if (json_number(j, "success", 0)) w->reply(d->owner, body ? body : &none, NULL, w->tag);
            else w->reply(d->owner, NULL, *why ? why : "the debugger refused", w->tag);
            free(w);
        }
    }
    arena_free(&mem);
    free(m);
    return 0;
}

// Splits what came in: headers, an empty line, and as many bytes as they said.
static void on_output(void *arg, const char *s, size_t n) { // its thread
    dap *d = arg;
    if (!n) {
        pthread_mutex_lock(&d->lock);
        d->out = NULL;
        pthread_mutex_unlock(&d->lock);
        on_main_thread(over, d);
        return;
    }
    if (d->len + n + 1 > d->cap) d->in = realloc(d->in, d->cap = (d->len + n + 1) * 2);
    if (!d->in) abort();
    memcpy(d->in + d->len, s, n);
    d->in[d->len += n] = 0;
    size_t at = 0;
    for (;;) {
        char *head = d->in + at, *body = strstr(head, "\r\n\r\n");
        if (!body) break;
        char *size = strstr(head, "Content-Length:");
        size_t len = size && size < body ? strtoul(size + 15, NULL, 10) : 0;
        body += 4;
        if (len > MOST) len = 0;
        if (d->in + d->len < body + len) break;
        message *m = malloc(sizeof *m + len + 1);
        if (!m) abort();
        m->d = d;
        memcpy(m->text, body, len);
        m->text[len] = 0;
        on_main_thread(deliver, m);
        at = body + len - d->in;
    }
    memmove(d->in, d->in + at, d->len - at + 1);
    d->len -= at;
}

dap *dap_start(char *const *argv, const char *dir, dap_calls calls, void *owner) {
    dap *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    d->calls = calls;
    d->owner = owner;
    pthread_mutex_init(&d->lock, NULL);
    pthread_mutex_lock(&d->lock); // it may end at once
    d->out = channel_start(argv, dir, on_output, d);
    int ok = d->out != NULL;
    pthread_mutex_unlock(&d->lock);
    if (!ok) { end(d); return NULL; }
    return d;
}

static void send(dap *d, const char *text) {
    arena mem = { 0 };
    char *all = arena_text(&mem, "Content-Length: %zu\r\n\r\n%s", strlen(text), text);
    if (getenv("STMOD_TEST_DAP")) fprintf(stderr, "[dap] > %.600s\n", text);
    pthread_mutex_lock(&d->lock);
    if (d->out && !channel_write(d->out, all, strlen(all))) channel_kill(d->out);
    pthread_mutex_unlock(&d->lock);
    arena_free(&mem);
}

void dap_ask(dap *d, dap_reply *reply, int tag, const char *command, const char *arguments, ...) {
    arena mem = { 0 };
    va_list args, again;
    va_start(args, arguments);
    va_copy(again, args);
    int n = vsnprintf(NULL, 0, arguments, args);
    char *more = arena_get(&mem, n + 1);
    vsnprintf(more, n + 1, arguments, again);
    va_end(again);
    va_end(args);
    if (reply) {
        waiting *w = malloc(sizeof *w);
        if (!w) abort();
        *w = (waiting){ d->asked, d->seq + 1, tag, reply };
        d->asked = w;
    }
    send(d, arena_text(&mem, "{\"seq\":%d,\"type\":\"request\",\"command\":\"%s\",\"arguments\":{%s}}", ++d->seq, command, more));
    arena_free(&mem);
}

void dap_answer(dap *d, const char *what, int id, const char *body) {
    arena mem = { 0 };
    send(d, arena_text(&mem, "{\"seq\":%d,\"type\":\"response\",\"request_seq\":%d,\"command\":\"%s\",\"success\":%s%s%s}", ++d->seq, id, what,
                       body ? "true" : "false", body ? ",\"body\":" : "", body ? body : ""));
    arena_free(&mem);
}

void dap_drop(dap *d) {
    d->owner = NULL;
    pthread_mutex_lock(&d->lock);
    if (d->out) channel_kill(d->out);
    pthread_mutex_unlock(&d->lock);
}
