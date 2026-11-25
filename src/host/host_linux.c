/* MP6 native port -- Linux/glibc (RK3326 AArch64) host backend (see
 * src/host/host.h for the seam contract).
 *
 * Adapted from src/host/host_android.c without JNI/bionic dependencies:
 *   - clock_gettime(CLOCK_MONOTONIC), nanosleep, clock_nanosleep, localtime_r
 *   - Kernel 4.4.189-safe low-4GB mmap reservation (plain-hint mmap first,
 *     then /proc/self/maps overlap check + MAP_FIXED fallback if free)
 *   - dl_iterate_phdr for mp6_host_image_below_4gb()
 *   - MP6_HOST_BASE -> executable directory -> "." resolution
 *   - MP6_SAVE_DIR / MP6_USER_DIR save & pref isolation
 *   - pthreads mutex/condvar/thread + sigaltstack SIGSEGV/SIGBUS/SIGILL/SIGFPE
 *     crash logger with dladdr + /proc/self/statm RSS reader.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "host.h"
#include "mp6_path.h"
#include "host_file_posix.h"
#include "host_precise_sleep.h"
#include "mp6_boot.h"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <link.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

/* Savestate carve-out: keep AFTER all headers so C tentative definitions stay
 * unaffected and only this TU's file-scope statics move to .mp6hbss/.mp6hdat. */
#include "mp6_host_section.h"

int mp6_host_init(void)
{
    return 1;
}

/* =======================================================================
 * Time
 * ======================================================================= */

uint64_t mp6_host_monotonic_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

void mp6_host_sleep_ns(uint64_t ns)
{
    struct timespec ts;
    if (ns == 0) {
        sched_yield();
        return;
    }
    ts.tv_sec = (time_t)(ns / 1000000000ull);
    ts.tv_nsec = (long)(ns % 1000000000ull);
    nanosleep(&ts, NULL);
}

static __thread Mp6PreciseSleep t_preciseSleep;

static void mp6_linux_wait_until(int64_t targetNs)
{
    struct timespec ts;
    ts.tv_sec = (time_t)(targetNs / 1000000000ll);
    ts.tv_nsec = (long)(targetNs % 1000000000ll);
    while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) == EINTR) {
    }
}

int mp6_host_sleep_until_ns(uint64_t deadlineNs)
{
    if (!mp6_precise_sleep_enabled(0)) return 0;
    mp6_precise_sleep(&t_preciseSleep, (int64_t)deadlineNs, mp6_linux_wait_until);
    return 1;
}

void mp6_host_wallclock(Mp6DateTime *out)
{
    struct timespec ts;
    struct tm tm;
    clock_gettime(CLOCK_REALTIME, &ts);
    localtime_r(&ts.tv_sec, &tm);
    out->year = tm.tm_year + 1900;
    out->mon  = tm.tm_mon + 1;
    out->day  = tm.tm_mday;
    out->hour = tm.tm_hour;
    out->min  = tm.tm_min;
    out->sec  = tm.tm_sec;
    out->msec = (int)(ts.tv_nsec / 1000000);
}

/* =======================================================================
 * Memory: mp6_host_arena_reserve / mp6_host_image_below_4gb
 * ======================================================================= */

static int mp6_proc_maps_range_free(uintptr_t base, size_t size)
{
    FILE *f;
    char line[512];
    uintptr_t reqEnd;

    if (size == 0) return 0;
    if (base > UINTPTR_MAX - size) return 0;
    reqEnd = base + size;

    f = fopen("/proc/self/maps", "r");
    if (!f) return 0;
    while (fgets(line, sizeof(line), f) != NULL) {
        unsigned long long mapStart = 0, mapEnd = 0;
        if (sscanf(line, "%llx-%llx", &mapStart, &mapEnd) == 2) {
            if ((uintptr_t)mapStart < reqEnd && (uintptr_t)mapEnd > base) {
                fclose(f);
                return 0;
            }
        }
    }
    fclose(f);
    return 1;
}

/* RK3326 kernels (4.4.189) do not support MAP_FIXED_NOREPLACE and silently
 * ignore unknown flags. First try a plain hint mmap; if the kernel picks a
 * different address, undo it, check /proc/self/maps for zero overlap, and
 * claim with MAP_FIXED only when proven free. */
static void *mp6_try_fixed_low(uintptr_t base, size_t size)
{
    void *want = (void *)base;
    void *got = mmap(want, size, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (got == want) {
        return got;
    }
    if (got != MAP_FAILED) {
        munmap(got, size);
    }
    if (!mp6_proc_maps_range_free(base, size)) {
        return NULL;
    }
    got = mmap(want, size, PROT_READ | PROT_WRITE,
               MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0);
    if (got == want) {
        return got;
    }
    if (got != MAP_FAILED) {
        munmap(got, size);
    }
    return NULL;
}

void *mp6_host_arena_reserve(uintptr_t preferredBase, size_t size)
{
    static const uintptr_t kCandidateBases[] = {
        0x80000000u, 0x90000000u, 0xA0000000u, 0xB0000000u,
        0x40000000u, 0x50000000u, 0x60000000u, 0x70000000u,
        0x20000000u, 0x30000000u,
    };
    size_t i;
    void *got = NULL;

    if (preferredBase != 0) {
        got = mp6_try_fixed_low(preferredBase, size);
        if (got && !mp6_host_range_below_4gb(got, size)) {
            munmap(got, size);
            got = NULL;
        }
    }
    for (i = 0; !got && i < sizeof(kCandidateBases) / sizeof(kCandidateBases[0]); i++) {
        got = mp6_try_fixed_low(kCandidateBases[i], size);
        if (got && mp6_host_range_below_4gb(got, size)) break;
        if (got) {
            munmap(got, size);
            got = NULL;
        }
    }
    if (!got) {
        got = mmap(NULL, size, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        if (got == MAP_FAILED) {
            return NULL;
        }
        if (!mp6_host_range_below_4gb(got, size)) {
            fprintf(stderr,
                    "[ERROR] mp6_host_arena_reserve: OS-picked range %p (+%zu bytes) is not "
                    "entirely below 4GB; refusing it\n",
                    got, size);
            munmap(got, size);
            return NULL;
        }
    }
    return got;
}

struct Mp6ImageQuery {
    uintptr_t probe_addr;
    int found;
    int below4g;
};

static int mp6_image_phdr_cb(struct dl_phdr_info *info, size_t size, void *data)
{
    struct Mp6ImageQuery *q = (struct Mp6ImageQuery *)data;
    uintptr_t lo = UINTPTR_MAX, hi = 0;
    int contains = 0;
    int i;
    (void)size;

    for (i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
        uintptr_t seg_lo, seg_hi;
        if (ph->p_type != PT_LOAD) continue;
        seg_lo = (uintptr_t)info->dlpi_addr + (uintptr_t)ph->p_vaddr;
        seg_hi = seg_lo + (uintptr_t)ph->p_memsz;
        if (seg_lo < lo) lo = seg_lo;
        if (seg_hi > hi) hi = seg_hi;
        if (q->probe_addr >= seg_lo && q->probe_addr < seg_hi) {
            contains = 1;
        }
    }
    if (contains) {
        q->found = 1;
        q->below4g = (hi != 0 && hi <= 0x100000000ull);
        return 1;
    }
    return 0;
}

int mp6_host_image_below_4gb(void)
{
    struct Mp6ImageQuery q;
    q.probe_addr = (uintptr_t)&mp6_host_image_below_4gb;
    q.found = 0;
    q.below4g = 0;
    dl_iterate_phdr(mp6_image_phdr_cb, &q);
    return q.found && q.below4g;
}

#define MP6_LINUX_STATE_RANGES_MAX 32
#define MP6_FILL4 0xA5A5A5A5u, 0xA5A5A5A5u, 0xA5A5A5A5u, 0xA5A5A5A5u
#define MP6_FILL16 MP6_FILL4, MP6_FILL4, MP6_FILL4, MP6_FILL4
__attribute__((used)) static volatile uint32_t g_stateRanges[4 + 2 * MP6_LINUX_STATE_RANGES_MAX] = {
    0x5353364Du, 0x454C4241u, /* "M6SSABLE" */
    0xA5A5A5A5u, 0xA5A5A5A5u, MP6_FILL16, MP6_FILL16, MP6_FILL16, MP6_FILL16
};

int mp6_host_image_writable_sections(Mp6HostImageSection *out, int maxOut)
{
    uint32_t count = g_stateRanges[2], i;
    if (g_stateRanges[3] != 0x7AB1E000u || count == 0 ||
        count > MP6_LINUX_STATE_RANGES_MAX || (int)count > maxOut) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        uint32_t start = g_stateRanges[4 + 2 * i];
        uint32_t end = g_stateRanges[5 + 2 * i];
        if (end <= start) return 0;
        snprintf(out[i].name, sizeof(out[i].name), "data%u", (unsigned)i);
        out[i].addr = (void *)(uintptr_t)start;
        out[i].size = end - start;
    }
    return (int)count;
}

/* =======================================================================
 * Paths & filesystem
 * ======================================================================= */

static const char *mp6_linux_base(void)
{
    static char base[1200];
    static int init;
    static int valid;
    if (!init) {
        const char *env = getenv("MP6_HOST_BASE");
        if (env && env[0]) {
            valid = mp6_path_copy_checked(base, sizeof(base), env) == 0;
        } else {
            char exePath[1200];
            ssize_t len = readlink("/proc/self/exe", exePath, sizeof(exePath) - 1);
            if (len > 0) {
                char *slash;
                exePath[len] = '\0';
                slash = strrchr(exePath, '/');
                if (slash == exePath) {
                    slash[1] = '\0';
                } else if (slash != NULL) {
                    *slash = '\0';
                }
                valid = mp6_path_copy_checked(base, sizeof(base), exePath) == 0;
            } else {
                valid = mp6_path_copy_checked(base, sizeof(base), ".") == 0;
            }
        }
        if (!valid) {
            mp6_path_copy_checked(base, sizeof(base), ".");
            valid = 1;
        }
        init = 1;
    }
    return valid ? base : ".";
}

const char *mp6_linux_host_base_dir(void)
{
    return mp6_linux_base();
}

int mp6_host_disc_root(char *buf, size_t n)
{
    const char *override = getenv("MP6_DISC_ROOT");
    const char *base = mp6_linux_base();
    char candidateRoot[1200];
    char candidateFst[1200];
    FILE *probe;

    if (override && override[0]) {
        if (mp6_path_copy_checked(candidateRoot, sizeof(candidateRoot), override) == 0 &&
            mp6_path_join_checked(candidateFst, sizeof(candidateFst), candidateRoot, "sys/fst.bin") == 0) {
            probe = fopen(candidateFst, "rb");
            if (probe) {
                fclose(probe);
                return mp6_path_copy_checked(buf, n, candidateRoot);
            }
        }
    }

    if (base == NULL ||
        mp6_path_join_checked(candidateRoot, sizeof(candidateRoot), base, "GP6E01") != 0 ||
        mp6_path_join_checked(candidateFst, sizeof(candidateFst), candidateRoot, "sys/fst.bin") != 0) {
        return -1;
    }
    probe = fopen(candidateFst, "rb");
    if (!probe) {
        return -1;
    }
    fclose(probe);
    return mp6_path_copy_checked(buf, n, candidateRoot);
}

int mp6_host_save_dir(char *buf, size_t n)
{
    const char *saveEnv = getenv("MP6_SAVE_DIR");
    const char *userEnv;
    const char *base;
    if (saveEnv != NULL && saveEnv[0] != '\0') {
        return mp6_path_copy_checked(buf, n, saveEnv);
    }
    userEnv = getenv("MP6_USER_DIR");
    if (userEnv != NULL && userEnv[0] != '\0') {
        return mp6_path_join_checked(buf, n, userEnv, "saves");
    }
    base = mp6_linux_base();
    return base ? mp6_path_join_checked(buf, n, base, "saves") : -1;
}

int mp6_host_pref_dir(char *buf, size_t n)
{
    const char *userEnv = getenv("MP6_USER_DIR");
    const char *base;
    if (userEnv != NULL && userEnv[0] != '\0') {
        return mp6_path_copy_checked(buf, n, userEnv);
    }
    base = mp6_linux_base();
    return base ? mp6_path_copy_checked(buf, n, base) : -1;
}

int mp6_host_mkdir(const char *path)
{
    struct stat st;
    if (path == NULL || path[0] == '\0') return -1;
    if (mkdir(path, 0755) != 0 && errno != EEXIST) return -1;
    if (lstat(path, &st) != 0 || !S_ISDIR(st.st_mode) || S_ISLNK(st.st_mode)) return -1;
    return 0;
}

uint64_t mp6_host_process_id(void)
{
    return (uint64_t)(unsigned long)getpid();
}

int mp6_host_sync_file_path(const char *path)
{
    int fd, ok;
    if (path == NULL) return -1;
    fd = open(path, O_RDWR | O_CLOEXEC);
    if (fd < 0) return -1;
    ok = fsync(fd) == 0 ? 0 : -1;
    if (close(fd) != 0) ok = -1;
    return ok;
}

int mp6_host_atomic_replace_file(const char *replacement, const char *destination)
{
    char parent[1200];
    char *slash;
    int dirfd, ok = 0;
    if (replacement == NULL || destination == NULL || destination[0] == '\0' ||
        mp6_path_copy_checked(parent, sizeof(parent), destination) != 0) return -1;
    slash = strrchr(parent, '/');
    if (slash == NULL) {
        if (mp6_path_copy_checked(parent, sizeof(parent), ".") != 0) return -1;
    } else if (slash == parent) {
        slash[1] = '\0';
    } else {
        *slash = '\0';
    }
    if (rename(replacement, destination) != 0) return -1;
    dirfd = open(parent, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (dirfd < 0) return -1;
    if (fsync(dirfd) != 0) ok = -1;
    if (close(dirfd) != 0) ok = -1;
    return ok;
}

/* =======================================================================
 * Mutex / semaphores / threads
 * ======================================================================= */

typedef char mp6_host_mutex_size_check[
    (sizeof(pthread_mutex_t) <= sizeof(((Mp6Mutex *)0)->opaque)) ? 1 : -1];

void mp6_host_mutex_init(Mp6Mutex *m)
{
    pthread_mutex_init((pthread_mutex_t *)m->opaque, NULL);
}

void mp6_host_mutex_lock(Mp6Mutex *m)
{
    pthread_mutex_lock((pthread_mutex_t *)m->opaque);
}

void mp6_host_mutex_unlock(Mp6Mutex *m)
{
    pthread_mutex_unlock((pthread_mutex_t *)m->opaque);
}

typedef struct {
    pthread_mutex_t lock;
    pthread_cond_t ready;
    unsigned count;
} Mp6HostSem;

typedef char mp6_host_sem_size_check[
    (sizeof(Mp6HostSem) <= sizeof(((Mp6Sem *)0)->opaque)) ? 1 : -1];

int mp6_host_sem_init(Mp6Sem *s)
{
    Mp6HostSem *h = (Mp6HostSem *)s->opaque;
    h->count = 0;
    return pthread_mutex_init(&h->lock, NULL) == 0 && pthread_cond_init(&h->ready, NULL) == 0;
}

void mp6_host_sem_post(Mp6Sem *s)
{
    Mp6HostSem *h = (Mp6HostSem *)s->opaque;
    pthread_mutex_lock(&h->lock);
    h->count++;
    pthread_cond_signal(&h->ready);
    pthread_mutex_unlock(&h->lock);
}

void mp6_host_sem_wait(Mp6Sem *s)
{
    Mp6HostSem *h = (Mp6HostSem *)s->opaque;
    pthread_mutex_lock(&h->lock);
    while (h->count == 0) pthread_cond_wait(&h->ready, &h->lock);
    h->count--;
    pthread_mutex_unlock(&h->lock);
}

int mp6_host_cpu_count(void)
{
    int n = (int)sysconf(_SC_NPROCESSORS_ONLN);
    return n > 0 ? n : 1;
}

typedef struct {
    void (*fn)(void *);
    void *arg;
} Mp6HostThreadThunk;

static void *mp6_host_thread_entry(void *param)
{
    Mp6HostThreadThunk t = *(Mp6HostThreadThunk *)param;
    free(param);
    t.fn(t.arg);
    return NULL;
}

int mp6_host_thread_start(void (*fn)(void *), void *arg)
{
    Mp6HostThreadThunk *t = (Mp6HostThreadThunk *)malloc(sizeof(*t));
    pthread_t th;
    int err;
    if (!t) return ENOMEM;
    t->fn = fn;
    t->arg = arg;
    err = pthread_create(&th, NULL, mp6_host_thread_entry, t);
    if (err != 0) {
        free(t);
        return err;
    }
    pthread_detach(th);
    return 0;
}

/* =======================================================================
 * Read-only content files (host_file_posix.h)
 * ======================================================================= */

struct Mp6HostFile {
    int fd;
};

Mp6HostFile *mp6_host_file_open(const char *utf8Path)
{
    Mp6HostFile *f;
    int fd = mp6_posix_file_open(utf8Path);
    if (fd < 0) return NULL;
    f = (Mp6HostFile *)malloc(sizeof(*f));
    if (f == NULL) {
        close(fd);
        return NULL;
    }
    f->fd = fd;
    return f;
}

int64_t mp6_host_file_size(Mp6HostFile *f)
{
    return f != NULL ? mp6_posix_file_size(f->fd) : -1;
}

int64_t mp6_host_file_read_at(Mp6HostFile *f, void *dst, size_t len, uint64_t offset)
{
    return f != NULL ? mp6_posix_file_read_at(f->fd, dst, len, offset) : -1;
}

void mp6_host_file_close(Mp6HostFile *f)
{
    if (f == NULL) return;
    close(f->fd);
    free(f);
}

int mp6_host_file_prefetch(const char *utf8Path, uint64_t offset, uint64_t len)
{
    (void)utf8Path;
    (void)offset;
    (void)len;
    return 0;
}

/* =======================================================================
 * Diagnostics
 * ======================================================================= */

size_t mp6_host_rss_bytes(void)
{
    FILE *f = fopen("/proc/self/statm", "r");
    unsigned long long vm_pages = 0, rss_pages = 0;
    if (!f) return 0;
    if (fscanf(f, "%llu %llu", &vm_pages, &rss_pages) != 2) {
        fclose(f);
        return 0;
    }
    fclose(f);
    return (size_t)rss_pages * (size_t)sysconf(_SC_PAGESIZE);
}

typedef int (*Mp6BacktraceFn)(void **, int);
typedef void (*Mp6BacktraceSymbolsFdFn)(void *const *, int, int);

static void mp6_crash_print_addr(const char *label, const void *addr)
{
    Dl_info di;
    if (addr && dladdr(addr, &di) && di.dli_sname) {
        fprintf(stderr, "  %s %p: %s+0x%llx (%s)\n", label, addr, di.dli_sname,
                (unsigned long long)((uintptr_t)addr - (uintptr_t)di.dli_saddr),
                di.dli_fname ? di.dli_fname : "?");
    } else if (addr && dladdr(addr, &di) && di.dli_fname) {
        fprintf(stderr, "  %s %p: <no symbol> (%s+0x%llx)\n", label, addr, di.dli_fname,
                (unsigned long long)((uintptr_t)addr - (uintptr_t)di.dli_fbase));
    } else {
        fprintf(stderr, "  %s %p: <no symbol>\n", label, addr);
    }
    fflush(stderr);
}

static void mp6_crash_sigaction(int sig, siginfo_t *si, void *uctx)
{
    const void *pc = NULL;
#if defined(__aarch64__)
    if (uctx) {
        pc = (const void *)(uintptr_t)((ucontext_t *)uctx)->uc_mcontext.pc;
    }
#else
    (void)uctx;
#endif
    fprintf(stderr, "\n[MP6-CRASH] fatal signal %d (%s) fault addr %p\n",
            sig, strsignal(sig), si ? si->si_addr : NULL);
    fflush(stderr);
    mp6_crash_print_addr("fault pc @", pc);
    {
        Mp6BacktraceFn bt = (Mp6BacktraceFn)dlsym(RTLD_DEFAULT, "backtrace");
        Mp6BacktraceSymbolsFdFn btfd =
            (Mp6BacktraceSymbolsFdFn)dlsym(RTLD_DEFAULT, "backtrace_symbols_fd");
        if (bt && btfd) {
            void *frames[32];
            int n = bt(frames, 32);
            fprintf(stderr, "[MP6-CRASH] backtrace (%d frames):\n", n);
            fflush(stderr);
            btfd(frames, n, fileno(stderr));
        }
        fflush(stderr);
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

void mp6_host_crash_install(void)
{
    static char altstack[64 * 1024];
    stack_t ss;
    struct sigaction sa;
    int sigs[] = { SIGSEGV, SIGBUS, SIGILL, SIGFPE };
    size_t i;

    memset(&ss, 0, sizeof(ss));
    ss.ss_sp = altstack;
    ss.ss_size = sizeof(altstack);
    sigaltstack(&ss, NULL);

    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = mp6_crash_sigaction;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    for (i = 0; i < sizeof(sigs) / sizeof(sigs[0]); i++) {
        sigaction(sigs[i], &sa, NULL);
    }
}

void mp6_symbolize_addr(void *addr, char *outBuf, size_t outBufSz)
{
    Dl_info di;
    if (outBufSz == 0) return;
    outBuf[0] = '\0';
    if (addr && dladdr(addr, &di) && di.dli_sname) {
        snprintf(outBuf, outBufSz, "%s+0x%llx", di.dli_sname,
                 (unsigned long long)((uintptr_t)addr - (uintptr_t)di.dli_saddr));
    } else {
        snprintf(outBuf, outBufSz, "<no symbol for %p>", addr);
    }
}
