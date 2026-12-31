// A connection to a debugger that speaks the Debug Adapter Protocol. All on the main thread.
#pragma once
#include "json.h"

typedef struct dap dap;
typedef struct {
    void (*event)(void *owner, const char *name, const json *body);
    // The debugger asks something: answer with dap_answer.
    void (*asked)(void *owner, const char *what, const json *arguments, int id);
    void (*over)(void *owner); // the last call: it is gone
} dap_calls;
// body is NULL if it failed, with the reason in problem. tag: as given to dap_ask.
typedef void dap_reply(void *owner, const json *body, const char *problem, int tag);

dap *dap_start(char *const *argv, const char *dir, dap_calls calls, void *owner); // NULL if it did not start
// arguments: printf-like, JSON without the outer braces. reply may be NULL.
void dap_ask(dap *d, dap_reply *reply, int tag, const char *command, const char *arguments, ...) __attribute__((format(printf, 5, 6)));
void dap_answer(dap *d, const char *what, int id, const char *body); // body: a JSON object; NULL: it failed
void dap_drop(dap *d); // ends it; no more calls, not even `over`
