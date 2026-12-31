// Everything we need from the operating system. posix.c and linux.c implement it.
// Paths use / everywhere; a system that does not has to convert them here.
#pragma once
#include "arena.h"
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

// Files
char *file_read(arena *a, const char *path, size_t *len); // with a zero byte added; NULL on error
int file_write(const char *path, const char *s, size_t len); // in place, keeps permissions and links
int path_exists(const char *path);
int path_is_file(const char *path);
double file_time(const char *path);             // when it last changed, to compare; 0 if there is none
FILE *temp_file(char *path, size_t size);       // creates one only this user can read, and fills in its path

// Threads and time
void start_thread(void *(*fn)(void *), void *arg); // detached
double now(void); // seconds since some moment

// Other programs. Output only; errors go nowhere.
typedef struct process process;
process *process_start(arena *a, char *const *argv, const char *dir); // NULL if not installed
char *process_read(arena *a, process *p, size_t *len); // until it closes its output
void process_kill(process *p);
void process_wait(process *p);                   // for its end; do not use p after this

// One we talk with through its input and output, on its own thread: `output` runs there,
// and its last call has len 0, when it has ended. That call always comes.
typedef struct channel channel;
channel *channel_start(char *const *argv, const char *dir, void (*output)(void *arg, const char *s, size_t len), void *arg);
int channel_write(channel *c, const char *s, size_t len); // never blocks; 0 if it does not listen
void channel_kill(channel *c);  // not after its last call

// A program in a pseudo-terminal, with its own thread. `output` runs on that thread and may
// block; its last call has len 0, when the program has ended.
typedef struct pty pty;
// argv: NULL for the user's shell. env: more variables for it, "NAME=value", ends with NULL; may be NULL.
pty *pty_start(char *const *argv, char *const *env, const char *dir, int cols, int rows, void (*output)(void *arg, const char *s, size_t len), void *arg);
void pty_write(pty *p, const char *s, size_t len); // never blocks
void pty_resize(pty *p, int cols, int rows, int width, int height);
int pty_dir(pty *p, char *out, size_t size);       // folder of the program in front; 0 if unknown
int pty_name(pty *p, char *out, size_t size);      // name of that program
int pty_pid(pty *p);
int pty_status(pty *p);                            // once it has ended: what it returned, or 128 + signal
void pty_stop(pty *p);                             // ends the program; its last output follows
void pty_close(pty *p);                            // the same, and do not use p after this

// Messages to and from the Python plugin
void ipc_init(void);                             // choose addresses; plugin_host inherits them
void ipc_listen(void (*handler)(char *msg));     // on a thread; call once windows exist
int ipc_send(const char *format, ...) __attribute__((format(printf, 1, 2))); // whether it arrived

// The program we are in
int os_is_program(const char *name);
int os_process_dir(int pid, char *out, size_t size);  // both return 0 if unknown
int os_process_name(int pid, char *out, size_t size);
uintptr_t os_image(size_t *size);                // where the executable is loaded
int os_patch(void **slot, void *fn);             // write to read-only data; 0 if done

// User interface
void on_main_thread(int (*fn)(void *), void *arg); // fn returns 0
void post(int (*fn)(void *msg), const char *msg);  // same, with a copy of msg, freed after it
void after(int ms, int (*fn)(void *));             // same, later
int os_has_focus(void *native_window);
void os_redraw(void *native_window);
void os_cursor(void *native_window, const char *name); // a CSS cursor name; NULL: back to what it was
void os_redraw_area(void *native_window, int x, int y, int w, int h);
void clipboard_copy(const char *s, int n);
void clipboard_paste(void (*done)(const char *text));
