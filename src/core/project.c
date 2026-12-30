#include "project.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void push(char ***list, int *n, char *s) {
    *list = realloc(*list, (*n + 1) * sizeof **list);
    (*list)[(*n)++] = s;
}

static int by_path(const void *a, const void *b) { return strcmp(*(char **)a, *(char **)b); }

project project_parse(const char *lines) {
    project p = { .text = strdup(lines) };
    char *save;
    for (char *l = strtok_r(p.text, "\n", &save); l; l = strtok_r(NULL, "\n", &save)) {
        if (*l == 'D') push(&p.folders, &p.nfolders, l + 1);
        if (*l == 'X') push(&p.skip_files, &p.nskip_files, l + 1);
        if (*l == 'N') push(&p.skip_folders, &p.nskip_folders, l + 1);
        if (*l == 'T' && p.nmodified) p.unsaved[p.nmodified - 1] = l + 1;
        if (*l == 'M') {
            int n = p.nmodified;
            push(&p.unsaved, &n, NULL);
            push(&p.modified, &p.nmodified, l + 1);
        }
        if (*l == 'M' || *l == 'O') push(&p.open, &p.nopen, l + 1);
    }
    // Sorted, so files of one folder are next to each other in the tree.
    if (p.nopen) qsort(p.open, p.nopen, sizeof *p.open, by_path);
    return p;
}

void project_free(project *p) {
    free(p->text); free(p->folders); free(p->open); free(p->modified);
    free(p->unsaved); free(p->skip_files); free(p->skip_folders);
    *p = (project){ 0 };
}

int project_modified(const project *p, const char *path) {
    for (int i = 0; i < p->nmodified; i++) if (!strcmp(p->modified[i], path)) return 1;
    return 0;
}

char *project_relative(const project *p, const char *path) {
    for (int i = 0; i < p->nfolders; i++) {
        const char *f = p->folders[i];
        int n = strlen(f);
        while (n && f[n - 1] == '/') n--;
        if (strncmp(path, f, n) || path[n] != '/') continue;
        if (p->nfolders > 1) while (n && f[n - 1] != '/') n--; // keep the folder's name
        else n++;
        return strdup(path + n);
    }
    return strdup(path);
}
