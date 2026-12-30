// What the plugin tells us about the active window: folders and open files.
#pragma once

typedef struct {
    char *text, **folders, **open, **modified; // modified: open with unsaved edits
    char **unsaved;                            // for searches: files with the text of `modified`, or NULL
    char **skip_files, **skip_folders;         // patterns from the settings
    int nfolders, nopen, nmodified, nskip_files, nskip_folders;
} project;

project project_parse(const char *lines); // one per line: D folder, M modified, O open,
                                          // T text of the last M, X and N files and folders to skip
void project_free(project *p);
int project_modified(const project *p, const char *path);
char *project_relative(const project *p, const char *path); // malloc'd
