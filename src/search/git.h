// Git status letters for the files in the results.
#pragma once
#include "search.h"

void git_cancel(void);  // lock held; a newer search started
void git_mark(int gen); // on the search thread, once search number gen is done
char git_letter(const char *xy); // from the two columns of `git status --porcelain`
