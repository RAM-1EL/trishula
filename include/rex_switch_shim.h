// Switch 2 (newlib, libounce): the 64-bit file names glibc has. Force-included in
// ReXGlue sources built for kaiHEN.
#pragma once
#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __cplusplus
extern "C++" {
#endif
typedef off_t off64_t;
#define fseeko64 fseeko
#define ftello64 ftello
#define ftruncate64 ftruncate
#define fstat64 fstat
#define stat64 stat
#define lseek64 lseek
#define open64 open
#define mmap64 mmap
#ifdef __cplusplus
}
#endif

// ---- signals, scheduling, affinity: absent on Horizon ---------------------------------
// ReXGlue's threading_posix.cpp uses realtime signals to suspend a thread or to run a
// callback on it; Horizon has no signals. The calls compile and fail (ENOSYS) so the
// code takes its error paths; the Switch-specific replacements are in threading_posix.cpp
// under REX_PLATFORM_SWITCH.
#include <signal.h>
#include <errno.h>
#include <pthread.h>
#ifndef SIGRTMIN
#define SIGRTMIN 34
#define SIGRTMAX 64
#endif
#ifndef SA_SIGINFO
#define SA_SIGINFO 4
#endif
#ifndef SA_RESTART
#define SA_RESTART 0x10000000
#endif
#ifndef SA_NODEFER
#define SA_NODEFER 0x40000000
#endif
#ifdef __cplusplus
struct rex_sigaction {
    void (*sa_handler)(int);
    void (*sa_sigaction)(int, siginfo_t*, void*);
    sigset_t sa_mask;
    int sa_flags;
};
static inline int rex_sigaction(int, const struct rex_sigaction*, struct rex_sigaction*) { errno = ENOSYS; return -1; }
#define sigaction rex_sigaction
static inline int pthread_sigqueue(pthread_t, int, const union sigval) { return ENOSYS; }
typedef struct { unsigned long bits; } cpu_set_t;
#define CPU_SETSIZE 64
#define CPU_ZERO(s) ((s)->bits = 0)
#define CPU_SET(i, s) ((s)->bits |= 1ul << (i))
#define CPU_ISSET(i, s) (((s)->bits >> (i)) & 1ul)
static inline int pthread_setaffinity_np(pthread_t, size_t, const cpu_set_t*) { return ENOSYS; }
static inline int pthread_getaffinity_np(pthread_t, size_t, cpu_set_t* s) { s->bits = 0x3F; return 0; }
static inline int pthread_setschedparam(pthread_t, int, const struct sched_param*) { return ENOSYS; }
static inline int pthread_getschedparam(pthread_t, int* p, struct sched_param* s) { *p = 0; s->sched_priority = 0; return 0; }
static inline int pthread_attr_setschedpolicy(pthread_attr_t*, int) { return 0; }
#endif

// ---- time ---------------------------------------------------------------------------------
#include <time.h>
#ifdef __cplusplus
extern "C" {
#endif
time_t timegm(struct tm* tm);  // newlib has none: switch_platform.cpp
#ifdef __cplusplus
}
#endif
