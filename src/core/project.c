#include "project.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int by_path(const void *a, const void *b) { return strcmp(*(char **)a, *(char **)b); }

project project_parse(const char *lines) {
    project p = { 0 };
    arena *a = &p.mem;
    char *save;
    for (char *l = strtok_r(arena_copy(a, lines, strlen(lines)), "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
        if (*l == 'D') arena_add(a, p.folders, p.nfolders) = l + 1;
        if (*l == 'X') arena_add(a, p.skip_files, p.nskip_files) = l + 1;
        if (*l == 'N') arena_add(a, p.skip_folders, p.nskip_folders) = l + 1;
        if (*l == 'T' && p.nmodified) p.unsaved[p.nmodified - 1] = l + 1;
        if (*l == 'M') {
            int n = p.nmodified;
            arena_add(a, p.unsaved, n) = NULL;
            arena_add(a, p.modified, p.nmodified) = l + 1;
        }
        if (*l == 'M' || *l == 'O') arena_add(a, p.open, p.nopen) = l + 1;
    }
    // Sorted, so files of one folder are next to each other in the tree.
    if (p.nopen) qsort(p.open, p.nopen, sizeof *p.open, by_path);
    return p;
}

int project_modified(const project *p, const char *path) {
    for (int i = 0; i < p->nmodified; i++) if (!strcmp(p->modified[i], path)) return 1;
    return 0;
}

char *project_relative(arena *a, const project *p, const char *path) {
    for (int i = 0; i < p->nfolders; i++) {
        const char *f = p->folders[i];
        int n = strlen(f);
        while (n && f[n - 1] == '/') n--;
        if (strncmp(path, f, n) || path[n] != '/') continue;
        if (p->nfolders > 1) while (n && f[n - 1] != '/') n--; // keep the folder's name
        else n++;
        return arena_copy(a, path + n, strlen(path + n));
    }
    return arena_copy(a, path, strlen(path));
}
