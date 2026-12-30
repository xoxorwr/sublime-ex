// What Linux and macOS have in common.
#define _GNU_SOURCE
#include "os.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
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

static char *read_all(int fd, size_t *len) {
    size_t cap = 65536;
    char *s = malloc(cap);
    *len = 0;
    for (ssize_t n; (n = read(fd, s + *len, cap - *len - 1));) {
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) { free(s); return NULL; }
        *len += n;
        if (cap - *len < 4096) s = realloc(s, cap *= 2);
    }
    s[*len] = 0;
    return s;
}

char *file_read(const char *path, size_t *len) {
    int fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) return NULL;
    char *s = read_all(fd, len);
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

double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

struct process { pid_t pid; int out; };

process *process_start(char *const *argv, const char *dir) {
    int fd[2], n = 0;
    pid_t pid = -1;
    while (environ[n]) n++;
    char **env = malloc((n + 1) * sizeof *env), **e = env;
    for (int i = 0; i < n; i++)
        if (strncmp(environ[i], "LD_PRELOAD=", 11) && strncmp(environ[i], "DYLD_INSERT_LIBRARIES=", 22)) *e++ = environ[i];
    *e = NULL;
#ifdef __APPLE__
    if (pipe(fd)) { free(env); return NULL; }
    fcntl(fd[0], F_SETFD, FD_CLOEXEC);
    fcntl(fd[1], F_SETFD, FD_CLOEXEC);
#else
    if (pipe2(fd, O_CLOEXEC)) { free(env); return NULL; }
#endif
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&fa, fd[1], 1);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addchdir_np(&fa, dir);
    int failed = posix_spawnp(&pid, argv[0], &fa, NULL, argv, env);
    posix_spawn_file_actions_destroy(&fa);
    free(env);
    close(fd[1]);
    if (failed) { close(fd[0]); return NULL; }
    process *p = malloc(sizeof *p);
    *p = (process){ pid, fd[0] };
    return p;
}

char *process_read(process *p, size_t *len) { return read_all(p->out, len); }
void process_kill(process *p) { kill(p->pid, SIGKILL); }

void process_free(process *p) {
    close(p->out);
    waitpid(p->pid, NULL, 0);
    free(p);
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

int ipc_send(const char *msg, int len) {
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
    static char buf[65536];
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
