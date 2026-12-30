// Undo for replace: the previous contents of the files, kept until Sublime quits.
#pragma once
#include "project.h"
#include <stddef.h>

typedef struct batch batch;
batch *undo_begin(void);
void undo_save(batch *b, const char *path, char *old, size_t old_len, const char *text, size_t len); // takes over old
void undo_commit(batch *b, int matches); // takes over b
void undo_ask(void);                     // undo the latest replace, once the plugin told us the open files
void undo_confirmed(project proj);       // takes over proj
void undo_forget(void);
