// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
/* popen/pclose for units whose libc.so.3 does not export them (the SDK links them in statically). */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>
extern char** environ;
static struct { FILE* f; pid_t pid; } g_open[16];
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
FILE* popen(const char* cmd, const char* mode) {
    int p[2], map[3], i, parent, child;
    const int reading = mode[0] == 'r';
    char* argv[4];
    struct inheritance in = { 0 };
    FILE* f;
    pid_t pid;
    if (pipe(p)) return NULL;
    parent = reading ? p[0] : p[1];
    child = reading ? p[1] : p[0];
    fcntl(parent, F_SETFD, FD_CLOEXEC);
    argv[0] = "sh"; argv[1] = "-c"; argv[2] = (char*)cmd; argv[3] = NULL;
    map[0] = reading ? 0 : child; map[1] = reading ? child : 1; map[2] = 2;
    f = fdopen(parent, reading ? "r" : "w");
    if (!f) { close(p[0]); close(p[1]); return NULL; }
    pid = spawn("/bin/sh", 3, map, &in, argv, environ);
    close(child);
    if (pid == -1) { const int e = errno; fclose(f); errno = e; return NULL; }
    pthread_mutex_lock(&g_lock);
    for (i = 0; i < 16 && g_open[i].f; ++i) {}
    if (i < 16) { g_open[i].f = f; g_open[i].pid = pid; }
    pthread_mutex_unlock(&g_lock);
    return f;
}
int pclose(FILE* f) {
    pid_t pid = -1;
    int i, st = -1;
    pthread_mutex_lock(&g_lock);
    for (i = 0; i < 16; ++i) if (g_open[i].f == f) { pid = g_open[i].pid; g_open[i].f = NULL; break; }
    pthread_mutex_unlock(&g_lock);
    fclose(f);
    if (pid == -1) return -1;
    while (waitpid(pid, &st, 0) == -1) if (errno != EINTR) return -1;
    return st;
}
