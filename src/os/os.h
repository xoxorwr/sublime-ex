// Everything we need from the operating system. posix.c and linux.c implement it.
// Paths use / everywhere; a system that does not has to convert them here.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

// Files
char *file_read(const char *path, size_t *len); // malloc'd, with a zero byte added; NULL on error
int file_write(const char *path, const char *s, size_t len); // in place, keeps permissions and links
int path_exists(const char *path);
FILE *temp_file(char *path, size_t size);       // creates one only this user can read, and fills in its path

// Threads and time
void start_thread(void *(*fn)(void *), void *arg); // detached
double now(void); // seconds since some moment

// Other programs. Output only; errors go nowhere.
typedef struct process process;
process *process_start(char *const *argv, const char *dir); // NULL if not installed
char *process_read(process *p, size_t *len);     // until it closes its output
void process_kill(process *p);
void process_free(process *p);                   // waits for it to end

// Messages to and from the Python plugin
void ipc_init(void);                             // choose addresses; plugin_host inherits them
void ipc_listen(void (*handler)(char *msg));     // on a thread; call once windows exist
int ipc_send(const char *msg, int len);

// The program we are in
int os_is_program(const char *name);
uintptr_t os_image(size_t *size);                // where the executable is loaded
int os_patch(void **slot, void *fn);             // write to read-only data; 0 if done

// User interface
void on_main_thread(int (*fn)(void *), void *arg); // fn returns 0
void after(int ms, int (*fn)(void *));             // same, later
void os_redraw(void *native_window);
void clipboard_copy(const char *s, int n);
void clipboard_paste(void (*done)(const char *text));
