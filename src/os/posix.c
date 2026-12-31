// What Linux and macOS have in common.
#define _GNU_SOURCE
#include "os.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifdef __APPLE__
#include <crt_externs.h>
#define environ (*_NSGetEnviron())
#else
extern char **environ;
#endif

static char *read_all(arena *a, int fd, size_t *len) {
    size_t cap = 4096;
    char *s = arena_get(a, cap);
    *len = 0;
    for (ssize_t n; (n = read(fd, s + *len, cap - *len - 1));) {
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return NULL;
        *len += n;
        if (cap - *len < cap / 4) { s = arena_grow(a, s, cap, cap * 2); cap *= 2; }
    }
    s[*len] = 0;
    return s;
}

char *file_read(arena *a, const char *path, size_t *len) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return NULL;
    char *s = read_all(a, fd, len);
    close(fd);
    return s;
}

int file_write(const char *path, const char *s, size_t len) {
    int fd = open(path, O_WRONLY | O_TRUNC | O_CLOEXEC), ok = fd >= 0;
    while (ok && len) {
        ssize_t n = write(fd, s, len);
        if (n <= 0) ok = 0;
        else { s += n; len -= n; }
    }
    return fd >= 0 && !close(fd) && ok;
}

int path_exists(const char *path) { return !access(path, F_OK); }
double file_time(const char *path) {
    struct stat st;
    if (stat(path, &st)) return 0;
#ifdef __APPLE__
    return st.st_mtimespec.tv_sec + st.st_mtimespec.tv_nsec / 1e9;
#else
    return st.st_mtim.tv_sec + st.st_mtim.tv_nsec / 1e9;
#endif
}
int path_is_file(const char *path) { struct stat st; return !stat(path, &st) && S_ISREG(st.st_mode); }

static const char *run_dir(void) { // a folder of this user only
    const char *dir = getenv("XDG_RUNTIME_DIR");
#ifdef __APPLE__
    if (!dir) dir = getenv("TMPDIR");
#endif
    return dir;
}

FILE *temp_file(char *path, size_t size) {
    const char *dir = run_dir();
    if (!dir || snprintf(path, size, "%s/stmod-results-XXXXXX", dir) >= (int)size) return NULL;
    int fd = mkstemp(path);
    return fd >= 0 ? fdopen(fd, "w") : NULL;
}

void start_thread(void *(*fn)(void *), void *arg) {
    pthread_t t;
    if (pthread_create(&t, NULL, fn, arg)) perror("[stmod] thread");
    else pthread_detach(t);
}

typedef struct { int (*fn)(void *); char msg[]; } posted;
static int deliver(void *arg) {
    posted *p = arg;
    p->fn(p->msg);
    free(p);
    return 0;
}
void post(int (*fn)(void *msg), const char *msg) {
    size_t n = strlen(msg) + 1;
    posted *p = malloc(sizeof *p + n);
    if (!p) return;
    p->fn = fn;
    memcpy(p->msg, msg, n);
    on_main_thread(deliver, p);
}

double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

// Our environment without what loads the mod, plus `extra` (ends with NULL).
static char **child_env(arena *a, char *const *extra) {
    static const char *const drop[] = { "LD_PRELOAD=", "DYLD_INSERT_LIBRARIES=", "STMOD_", NULL };
    int n = 0, k = 0;
    while (environ[n]) n++;
    while (extra[k]) k++;
    char **env = arena_get(a, (n + k + 1) * sizeof *env), **e = env;
    for (int i = 0; i < n; i++) {
        int keep = 1;
        for (int j = 0; drop[j]; j++) keep &= strncmp(environ[i], drop[j], strlen(drop[j])) != 0;
        for (int j = 0; j < k; j++) keep &= strncmp(environ[i], extra[j], strcspn(extra[j], "=") + 1) != 0;
        if (keep) *e++ = environ[i];
    }
    memcpy(e, extra, (k + 1) * sizeof *e);
    return env;
}

struct process { pid_t pid; int out; };

process *process_start(arena *a, char *const *argv, const char *dir) {
    int fd[2];
    pid_t pid = -1;
    char **env = child_env(a, (char *[]){ NULL });
#ifdef __APPLE__
    if (pipe(fd)) return NULL;
    fcntl(fd[0], F_SETFD, FD_CLOEXEC);
    fcntl(fd[1], F_SETFD, FD_CLOEXEC);
#else
    if (pipe2(fd, O_CLOEXEC)) return NULL;
#endif
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addchdir_np(&fa, dir);
    int failed = posix_spawnp(&pid, argv[0], &fa, NULL, argv, env);
    posix_spawn_file_actions_destroy(&fa);
    close(fd[1]);
    if (failed) { close(fd[0]); return NULL; }
    process *p = arena_get(a, sizeof *p);
    *p = (process){ pid, fd[0] };
    return p;
}

char *process_read(arena *a, process *p, size_t *len) { return read_all(a, p->out, len); }
void process_kill(process *p) { kill(p->pid, SIGKILL); }

void process_wait(process *p) {
    close(p->out);
    waitpid(p->pid, NULL, 0);
}

struct channel {
    pid_t pid;
    int in, out;
    void (*output)(void *, const char *, size_t);
    void *arg;
};

static void *channel_run(void *arg) {
    channel *c = arg;
    static __thread char buf[65536];
    for (ssize_t n; (n = read(c->out, buf, sizeof buf)) > 0 || (n < 0 && errno == EINTR);) if (n > 0) c->output(c->arg, buf, n);
    kill(c->pid, SIGKILL); // it closed its output, so there is no use for it
    waitpid(c->pid, NULL, 0);
    c->output(c->arg, NULL, 0);
    close(c->in);
    close(c->out);
    free(c);
    return NULL;
}

channel *channel_start(char *const *argv, const char *dir, void (*output)(void *, const char *, size_t), void *arg) {
    int fd[2];
    pid_t pid = -1;
    arena mem = { 0 };
    // Else a debugger may first download symbols of system libraries, which can take minutes.
    char **env = child_env(&mem, (char *[]){ "DEBUGINFOD_URLS=", NULL });
    channel *c = calloc(1, sizeof *c);
    // One socket for both ways, as writing to it when nobody listens can be told not to raise a signal.
    if (!c || socketpair(AF_UNIX, SOCK_STREAM, 0, fd)) { free(c); arena_free(&mem); return NULL; }
    fcntl(fd[0], F_SETFD, FD_CLOEXEC);
    fcntl(fd[1], F_SETFD, FD_CLOEXEC);
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, fd[1], 0);
    posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addchdir_np(&fa, dir);
    // Sublime's files are not for it.
#ifdef __APPLE__
    const int alone = POSIX_SPAWN_CLOEXEC_DEFAULT;
#else
    const int alone = 0;
    posix_spawn_file_actions_addclosefrom_np(&fa, 3);
#endif
    // A session of its own, as a debugger must not see our terminal, and all signals, of which Sublime ignores some.
    posix_spawnattr_t at;
    sigset_t none, every;
    sigemptyset(&none);
    sigfillset(&every);
    sigdelset(&every, SIGKILL);
    sigdelset(&every, SIGSTOP);
    posix_spawnattr_init(&at);
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF | alone);
    posix_spawnattr_setsigmask(&at, &none);
    posix_spawnattr_setsigdefault(&at, &every);
    int failed = posix_spawnp(&pid, argv[0], &fa, &at, argv, env);
    posix_spawnattr_destroy(&at);
    posix_spawn_file_actions_destroy(&fa);
    arena_free(&mem);
    close(fd[1]);
    *c = (channel){ pid, fd[0], dup(fd[0]), output, arg };
    fcntl(c->out, F_SETFD, FD_CLOEXEC);
    if (failed) { close(c->in); close(c->out); free(c); return NULL; }
    start_thread(channel_run, c);
    return c;
}

int channel_write(channel *c, const char *s, size_t len) {
#ifdef __APPLE__
    int flags = MSG_DONTWAIT;
    setsockopt(c->in, SOL_SOCKET, SO_NOSIGPIPE, &(int){ 1 }, sizeof(int));
#else
    int flags = MSG_DONTWAIT | MSG_NOSIGNAL;
#endif
    while (len) {
        ssize_t n = send(c->in, s, len, flags);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return 0;
        s += n;
        len -= n;
    }
    return 1;
}
void channel_kill(channel *c) { kill(c->pid, SIGKILL); }

struct pty {
    pid_t pid;
    int fd, wake[2];
    pthread_mutex_t lock; // guards the rest
    char *out; size_t len, cap; // to write
    int stop, closed, ended, status;
    void (*output)(void *, const char *, size_t);
    void *arg;
};

static void pty_free(pty *p) {
    close(p->fd);
    close(p->wake[0]);
    close(p->wake[1]);
    pthread_mutex_destroy(&p->lock);
    free(p->out);
    free(p);
}

static int reaped(pid_t pid, int *status, int ms) {
    for (;; ms -= 10) {
        int s, r = waitpid(pid, &s, WNOHANG);
        if (r) { *status = r < 0 ? 0 : WIFEXITED(s) ? WEXITSTATUS(s) : 128 + WTERMSIG(s); return 1; }
        if (ms <= 0) return 0;
        usleep(10000);
    }
}
static int reap(pid_t pid, int leaving) { // hang up; if it does not listen, end it
    int status = 0;
    if (leaving && reaped(pid, &status, 200)) { kill(-pid, SIGHUP); return status; } // it closed its terminal, so it is about to end
    kill(-pid, SIGHUP);
    kill(pid, SIGHUP);
    if (reaped(pid, &status, 2000)) return status;
    kill(-pid, SIGKILL);
    kill(pid, SIGKILL);
    reaped(pid, &status, 5000);
    return status;
}

static void *pty_run(void *arg) {
    pty *p = arg;
    static __thread char buf[65536];
    int stop;
    for (;;) {
        pthread_mutex_lock(&p->lock);
        stop = p->closed || p->stop;
        int writing = p->len > 0;
        pthread_mutex_unlock(&p->lock);
        if (stop) break;
        struct pollfd f[2] = { { p->fd, POLLIN | (writing ? POLLOUT : 0), 0 }, { p->wake[0], POLLIN, 0 } };
        if (poll(f, 2, -1) < 0 && errno != EINTR) break;
        if (f[1].revents) while (read(p->wake[0], buf, 64) > 0) {}
        if (f[0].revents & POLLOUT) {
            pthread_mutex_lock(&p->lock);
            ssize_t n = write(p->fd, p->out, p->len);
            if (n > 0) memmove(p->out, p->out + n, p->len -= n);
            pthread_mutex_unlock(&p->lock);
        }
        if (f[0].revents & (POLLIN | POLLHUP | POLLERR)) {
            ssize_t n = read(p->fd, buf, sizeof buf);
            if (n > 0) p->output(p->arg, buf, n);
            else if (!n || (errno != EAGAIN && errno != EINTR)) break; // EIO: the shell is gone
        }
    }
    p->status = reap(p->pid, !stop);
    p->output(p->arg, NULL, 0);
    pthread_mutex_lock(&p->lock);
    p->ended = 1;
    int unused = p->closed;
    pthread_mutex_unlock(&p->lock);
    if (unused) pty_free(p);
    return NULL;
}

static void set_flags(int fd) {
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
}

pty *pty_start(char *const *run, char *const *more, const char *dir, int cols, int rows, void (*output)(void *, const char *, size_t), void *arg) {
    const char *shell = getenv("SHELL");
    if (!shell || !*shell) shell = "/bin/sh";
    int fd = posix_openpt(O_RDWR | O_NOCTTY);
    const char *name = fd >= 0 && !grantpt(fd) && !unlockpt(fd) ? ptsname(fd) : NULL;
    pty *p = name ? calloc(1, sizeof *p) : NULL;
    if (!p || pipe(p->wake)) { if (fd >= 0) close(fd); free(p); return NULL; }
    p->fd = fd;
    p->output = output;
    p->arg = arg;
    pthread_mutex_init(&p->lock, NULL);
    set_flags(fd);
    set_flags(p->wake[0]);
    set_flags(p->wake[1]);
    pty_resize(p, cols, rows, 0, 0);
    arena mem = { 0 };
    char *ours[] = { "TERM=xterm-256color", "COLORTERM=truecolor", "TERM_PROGRAM=sublime-ex" }, **extra = NULL;
    int n = 0;
    for (int i = 0; i < 3; i++) arena_add(&mem, extra, n) = ours[i];
    for (; more && *more; more++) arena_add(&mem, extra, n) = *more;
    arena_add(&mem, extra, n) = NULL;
    char **env = child_env(&mem, extra), *alone[] = { (char *)shell, NULL };
    char *const *argv = run ? run : alone;
    p->pid = fork();
    if (!p->pid) { // only async-signal-safe calls from here
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, NULL);
        for (int i = 1; i < NSIG; i++) signal(i, SIG_DFL); // Sublime ignores some
        setsid();
        int tty = open(name, O_RDWR);
        if (tty < 0) _exit(1);
        ioctl(tty, TIOCSCTTY, 0);
        for (int i = 0; i < 3; i++) dup2(tty, i);
        for (int i = 3; i < 4096; i++) close(i);
        if (chdir(dir)) {}
        execve(argv[0], argv, env);
        _exit(127);
    }
    arena_free(&mem);
    pthread_t t;
    if (p->pid < 0 || pthread_create(&t, NULL, pty_run, p)) {
        if (p->pid > 0) reap(p->pid, 0);
        pty_free(p);
        return NULL;
    }
    pthread_detach(t);
    return p;
}

static void wake(pty *p) { if (write(p->wake[1], "", 1) < 0) {} } // a full pipe wakes it too

void pty_write(pty *p, const char *s, size_t len) {
    pthread_mutex_lock(&p->lock);
    if (p->len + len > p->cap) p->out = realloc(p->out, p->cap = (p->len + len) * 2);
    memcpy(p->out + p->len, s, len);
    p->len += len;
    pthread_mutex_unlock(&p->lock);
    wake(p);
}

void pty_resize(pty *p, int cols, int rows, int width, int height) {
    struct winsize w = { .ws_col = cols, .ws_row = rows, .ws_xpixel = width, .ws_ypixel = height };
    ioctl(p->fd, TIOCSWINSZ, &w);
}

static int in_front(pty *p) {
    pid_t pid = tcgetpgrp(p->fd);
    return pid > 0 ? pid : p->pid;
}
int pty_dir(pty *p, char *out, size_t size) { return os_process_dir(in_front(p), out, size) || os_process_dir(p->pid, out, size); }
int pty_name(pty *p, char *out, size_t size) { return os_process_name(in_front(p), out, size) || os_process_name(p->pid, out, size); }

int pty_pid(pty *p) { return p->pid; }
int pty_status(pty *p) { return p->status; }

void pty_stop(pty *p) {
    pthread_mutex_lock(&p->lock);
    p->stop = 1;
    if (!p->ended) wake(p);
    pthread_mutex_unlock(&p->lock);
}

void pty_close(pty *p) {
    pthread_mutex_lock(&p->lock);
    p->closed = 1;
    int ended = p->ended;
    if (!ended) wake(p); // under the lock: the thread may free p right after it
    pthread_mutex_unlock(&p->lock);
    if (ended) pty_free(p);
}

// Remove sockets left behind by instances that no longer run.
static void sweep(const char *dir) {
    DIR *d = opendir(dir);
    if (!d) return;
    for (struct dirent *f; (f = readdir(d));) {
        int pid, used = 0;
        if (sscanf(f->d_name, "stmod-%d%n", &pid, &used) != 1) continue;
        const char *rest = f->d_name + used;
        if ((strcmp(rest, ".sock") && strcmp(rest, "-hook.sock")) || pid <= 0) continue;
        if (kill(pid, 0) && errno == ESRCH) unlinkat(dirfd(d), f->d_name, 0);
    }
    closedir(d);
}

void ipc_init(void) {
    const char *dir = run_dir();
    char path[sizeof ((struct sockaddr_un *)0)->sun_path];
    if (!dir) return;
    sweep(dir);
    if (snprintf(path, sizeof path, "%s/stmod-%d.sock", dir, getpid()) < (int)sizeof path)
        setenv("STMOD_SOCKET", path, 1);
    if (snprintf(path, sizeof path, "%s/stmod-%d-hook.sock", dir, getpid()) < (int)sizeof path)
        setenv("STMOD_HOOK_SOCKET", path, 1);
}

static int open_socket(const char *var, struct sockaddr_un *sa) {
    const char *path = getenv(var);
    *sa = (struct sockaddr_un){ .sun_family = AF_UNIX };
    if (!path || strlen(path) >= sizeof sa->sun_path) return -1;
    strcpy(sa->sun_path, path);
#ifdef __APPLE__
    int fd = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (fd >= 0) fcntl(fd, F_SETFD, FD_CLOEXEC);
    return fd;
#else
    return socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
#endif
}

int ipc_send(const char *format, ...) {
    char msg[9000];
    va_list args;
    va_start(args, format);
    int len = vsnprintf(msg, sizeof msg, format, args);
    va_end(args);
    if (len < 0 || len >= (int)sizeof msg) return 0;
    struct sockaddr_un sa;
    int fd = open_socket("STMOD_SOCKET", &sa);
    if (fd < 0) return 0;
    int ok = sendto(fd, msg, len, MSG_DONTWAIT, (struct sockaddr *)&sa, sizeof sa) == len;
    close(fd);
    return ok;
}

static void (*handle)(char *msg);

static void *receive(void *arg) {
    int fd = (int)(intptr_t)arg;
    static char buf[1 << 18]; // more than a message can be
    for (ssize_t n; (n = recv(fd, buf, sizeof buf - 1, 0)) >= 0;) {
        buf[n] = 0;
        handle(buf);
    }
    return NULL;
}

void ipc_listen(void (*handler)(char *msg)) {
    struct sockaddr_un sa;
    int fd = open_socket("STMOD_HOOK_SOCKET", &sa);
    if (fd < 0) return;
    handle = handler;
    unlink(sa.sun_path);
    if (bind(fd, (struct sockaddr *)&sa, sizeof sa)) { perror("[stmod] socket"); close(fd); }
    else start_thread(receive, (void *)(intptr_t)fd);
}
