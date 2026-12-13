/* SPDX-License-Identifier: MIT */
/* The few system calls newlib (arm-none-eabi) asks of its host, for FM-1 Vita: the cores may use libc (snprintf,
 * the maths), but nothing here reaches the system. malloc takes a fixed heap in .bss; files and consoles are
 * absent (the host does its own files through the Vita's calls). Used by the Vita build and the qemu test. */
#include <stddef.h>
#include <stdint.h>
#include <errno.h>
#include <sys/stat.h>
#include <sys/types.h>

#undef errno
extern int errno;

#define HEAP_SIZE (2u * 1024u * 1024u)
static uint8_t heap[HEAP_SIZE] __attribute__((aligned(16)));
static size_t heap_used;

void *_sbrk(ptrdiff_t incr)
{
    size_t old = heap_used;
    if (incr < 0 ? (size_t)-incr > heap_used : heap_used + (size_t)incr > HEAP_SIZE) { errno = ENOMEM; return (void *)-1; }
    heap_used += (size_t)incr;
    return heap + old;
}

int _write(int fd, const char *buf, int n) { (void)fd; (void)buf; return n; }
int _read(int fd, char *buf, int n) { (void)fd; (void)buf; (void)n; return 0; }
int _close(int fd) { (void)fd; return -1; }
int _open(const char *path, int flags, int mode) { (void)path; (void)flags; (void)mode; errno = ENOENT; return -1; }
int _lseek(int fd, int off, int whence) { (void)fd; (void)off; (void)whence; return 0; }
int _fstat(int fd, struct stat *st) { (void)fd; st->st_mode = S_IFCHR; return 0; }
int _isatty(int fd) { (void)fd; return 1; }
int _getpid(void) { return 1; }
int _kill(int pid, int sig) { (void)pid; (void)sig; errno = EINVAL; return -1; }
void _exit(int status) { (void)status; for (;;) {} }
int _gettimeofday(void *tv, void *tz) { (void)tv; (void)tz; errno = ENOSYS; return -1; }
int _times(void *buf) { (void)buf; return -1; }
int _unlink(const char *p) { (void)p; return -1; }
int _link(const char *a, const char *b) { (void)a; (void)b; return -1; }
int _stat(const char *p, struct stat *st) { (void)p; (void)st; return -1; }

/* C++: a pure virtual call, or an object's static destructor registered at start (never run here) */
void __cxa_pure_virtual(void) { for (;;) {} }
int __cxa_atexit(void (*f)(void *), void *p, void *d) { (void)f; (void)p; (void)d; return 0; }
void *__dso_handle = 0;

/* Runs the static constructors (C++ globals, __attribute__((constructor))): the host's entry calls this first,
 * after .bss is zero. */
extern void (*__preinit_array_start[])(void), (*__preinit_array_end[])(void);
extern void (*__init_array_start[])(void), (*__init_array_end[])(void);
void fw_run_constructors(void)
{
    void (**f)(void);
    for (f = __preinit_array_start; f < __preinit_array_end; f++) (*f)();
    for (f = __init_array_start; f < __init_array_end; f++) (*f)();
}

/* clock_gettime: newlib for bare ARM has none; the host's microsecond clock (fw.h fw_clock_us) for every clock id.
 * Weak, so a core that brings its own wins. */
#include <time.h>
uint64_t fw_clock_us(void);
__attribute__((weak)) int clock_gettime(clockid_t id, struct timespec *ts)
{
    uint64_t us = fw_clock_us();
    (void)id;
    ts->tv_sec = (time_t)(us / 1000000u);
    ts->tv_nsec = (long)(us % 1000000u) * 1000L;
    return 0;
}

/* processes: none on the Vita. The Felucca-family web builds link the desktop test driver's helpers (hostsim.c:
 * render farms with fork/pipe) that the plugin never calls; these keep the link whole and fail if ever reached. */
int _fork(void) { errno = ENOSYS; return -1; }
int _execve(const char *p, char *const a[], char *const e[]) { (void)p; (void)a; (void)e; errno = ENOSYS; return -1; }
int _wait(int *s) { (void)s; errno = ENOSYS; return -1; }
int pipe(int fd[2]) { (void)fd; errno = ENOSYS; return -1; }
int waitpid(int pid, int *s, int o) { (void)pid; (void)s; (void)o; errno = ENOSYS; return -1; }
