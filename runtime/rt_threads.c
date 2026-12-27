#ifndef GM_FREESTANDING
static void gm_fiber_pool_free(void);
#ifdef GM_WASI
/* ---- threads ---------------------------------------------------------------------------- */

/* WASI has one thread, whose stack the linker sets up, as large as GM_MAIN_STACK_SIZE
 * elsewhere. A program that switches fibers runs its entry under the fiber driver
 * (gm_wasi_drive), which the context switch needs at the bottom of the stack. */
static int gm_wasi_drive(int (*f)(gm_node *), gm_node *cx);

GM_API int gm_run_main(int (*f)(gm_node *), gm_node *cx) {
    int status = f(cx);
    gm_fiber_pool_free();
    return gm_finish_main(status);
}
GM_API int gm_run_main_fibers(int (*f)(gm_node *), gm_node *cx) {
    int status = gm_wasi_drive(f, cx);
    gm_fiber_pool_free();
    return gm_finish_main(status);
}
GM_API void gm_run_export(int (*f)(gm_node *)) { (void)f(NULL); }

#ifdef GM_SAFE
GM_API int64_t gm_thread_spawn(gm_sptr f, gm_sptr arg) {
    (void)f; (void)arg;
    return gm_io_error(ENOTSUP);
}
#else
GM_API int64_t gm_thread_spawn(void *f, void *arg) {
    (void)f; (void)arg;
    return gm_io_error(ENOTSUP);
}
#endif
/* No thread can have been spawned, so there is none to join or detach. */
GM_API int64_t gm_thread_join(int64_t h) { (void)h; return gm_io_error(EINVAL); }
GM_API int64_t gm_thread_detach(int64_t h) { (void)h; return gm_io_error(EINVAL); }
GM_API void gm_thread_yield(void) {}

/* No other thread can change the word: a wait with a timeout sleeps it out, and one without
 * returns at once (a spurious wake-up, which callers allow for). */
GM_API int64_t gm_futex_wait(uint32_t *addr, uint32_t expected, int64_t timeout_ns) {
    if (timeout_ns > 0 && __atomic_load_n(addr, __ATOMIC_ACQUIRE) == expected) gm_clock_sleep((uint64_t)timeout_ns);
    return 0;
}
GM_API int64_t gm_futex_wake(uint32_t *addr, uint32_t n) {
    (void)addr; (void)n;
    return 0;
}
GM_API uint32_t gm_cpu_count(void) { return 1; }
#elif !defined(_WIN32)
/* ---- threads ---------------------------------------------------------------------------- */

/* `detached` and `finished` are guarded by gm_rt_lock: whichever of the thread's end and
 * the call to detach it comes second frees the record. */
#ifdef GM_SAFE
typedef struct { pthread_t t; void (*f)(gm_sptr); gm_sptr arg; int detached, finished; } gm_thread;
#else
typedef struct { pthread_t t; void (*f)(void *); void *arg; int detached, finished; } gm_thread;
#endif

/* The stack size of the threads the runtime starts. */
#define GM_THREAD_STACK_SIZE ((size_t)8 << 20)

static void *gm_thread_main(void *p) {
    gm_thread_stack();
#ifdef GM_SAFE
    gm_safe_thread_begin();
#endif
    gm_thread *t = (gm_thread *)p;
    t->f(t->arg);
    gm_fiber_pool_free();
#ifdef GM_SAFE
    gm_safe_thread_end();
#endif
    gm_rt_acquire();
    if (t->detached) {
        gm_rt_release();
        free(t);
    } else {
        t->finished = 1;
        gm_rt_release();
    }
    return NULL;
}

/* The stack of the thread that runs the program's entry function: larger than a
 * typical process default, so deep recursion behaves alike on every host. */
#define GM_MAIN_STACK_SIZE ((size_t)64 << 20)

typedef struct { int (*f)(gm_node *); gm_node *cx; int status; } gm_main_call;

static void *gm_main_thread(void *p) {
    gm_thread_stack();
#ifdef GM_SAFE
    gm_safe_thread_begin();
#endif
    gm_main_call *c = (gm_main_call *)p;
    c->status = c->f(c->cx);
    gm_fiber_pool_free();
#ifdef GM_SAFE
    gm_safe_thread_end();
#endif
    return NULL;
}

/* Runs entry `f` under context `cx` on a thread of its own and returns its status;
 * on the calling thread if no such thread can be started. */
GM_API int gm_run_main(int (*f)(gm_node *), gm_node *cx) {
    gm_main_call c = {f, cx, 0};
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, GM_MAIN_STACK_SIZE);
    pthread_t t;
    int r = pthread_create(&t, &attr, gm_main_thread, &c);
    pthread_attr_destroy(&attr);
    if (r != 0) {
        gm_main_thread(&c);
        return gm_finish_main(c.status);
    }
    pthread_join(t, NULL);
    return gm_finish_main(c.status);
}

/* A thread's handle names it in this table (see gm_table). */
static gm_table gm_threads;

#ifdef GM_SAFE
GM_API int64_t gm_thread_spawn(gm_sptr f, gm_sptr arg) {
    void *entry = gm_safe_check_fn(f, 0, NULL, 0, 0);
    __atomic_store_n(&gm_safe_threaded, 1, __ATOMIC_SEQ_CST);
    gm_thread *t = (gm_thread *)malloc(sizeof *t);
    if (t == NULL) return gm_io_error(ENOMEM);
    t->f = (void (*)(gm_sptr))entry;
    t->arg = arg;
#else
GM_API int64_t gm_thread_spawn(void *f, void *arg) {
    gm_thread *t = (gm_thread *)malloc(sizeof *t);
    if (t == NULL) return gm_io_error(ENOMEM);
    t->f = (void (*)(void *))f;
    t->arg = arg;
#endif
    t->detached = t->finished = 0;
    int64_t h = gm_table_add(&gm_threads, t);
    if (h == 0) {
        free(t);
        return gm_io_error(ENOMEM);
    }
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, GM_THREAD_STACK_SIZE);
    int r = pthread_create(&t->t, &attr, gm_thread_main, t);
    pthread_attr_destroy(&attr);
    if (r != 0) {
        gm_rt_acquire();
        gm_table_take(&gm_threads, h);
        gm_rt_release();
        free(t);
        return gm_io_error(r);
    }
    return h;
}

/* Takes the thread of handle h out of the table; NULL if h is not the handle of a live thread. */
static gm_thread *gm_thread_take(int64_t h) {
    gm_rt_acquire();
    gm_thread *t = (gm_thread *)gm_table_take(&gm_threads, h);
    gm_rt_release();
    return t;
}

GM_API int64_t gm_thread_join(int64_t h) {
    gm_flush();
    gm_thread *t = gm_thread_take(h);
    if (t == NULL) return gm_io_error(EBADF);
    int r = pthread_join(t->t, NULL);
    free(t);
    return r == 0 ? 0 : gm_io_error(r);
}

GM_API int64_t gm_thread_detach(int64_t h) {
    gm_rt_acquire();
    gm_thread *t = (gm_thread *)gm_table_take(&gm_threads, h);
    if (t == NULL) {
        gm_rt_release();
        return gm_io_error(EBADF);
    }
    int done = t->finished;
    pthread_t tid = t->t;
    t->detached = 1;
    gm_rt_release();
    int r = pthread_detach(tid);
    if (done) free(t);
    return r == 0 ? 0 : gm_io_error(r);
}

GM_API void gm_thread_yield(void) { sched_yield(); }

#if defined(__linux__) && (defined(SYS_futex) || defined(SYS_futex_time64))
static long gm_futex(uint32_t *addr, int op, uint32_t val, int64_t timeout_ns) {
#if __SIZEOF_POINTER__ == 4 && defined(SYS_futex_time64)
    /* A 32-bit system has a call that takes 64-bit times (Linux 5.1) and, except on newer
     * machines such as RISC-V, an older one that takes 32-bit ones. */
    struct { int64_t sec, nsec; } t64 = {timeout_ns / 1000000000, timeout_ns % 1000000000};
    long r = syscall(SYS_futex_time64, addr, op, val, timeout_ns >= 0 ? &t64 : NULL, NULL, 0);
#ifdef SYS_futex
    if (r != 0 && errno == ENOSYS) {
        int64_t sec = timeout_ns / 1000000000;
        struct { int32_t sec, nsec; } t32 = {sec > INT32_MAX ? INT32_MAX : (int32_t)sec, (int32_t)(timeout_ns % 1000000000)};
        r = syscall(SYS_futex, addr, op, val, timeout_ns >= 0 ? &t32 : NULL, NULL, 0);
    }
#endif
    return r;
#else
    struct timespec t = {(time_t)(timeout_ns / 1000000000), (long)(timeout_ns % 1000000000)};
    return syscall(SYS_futex, addr, op, val, timeout_ns >= 0 ? &t : NULL, NULL, 0);
#endif
}

GM_API int64_t gm_futex_wait(uint32_t *addr, uint32_t expected, int64_t timeout_ns) {
    gm_flush();
    /* FUTEX_WAIT_PRIVATE */
    long r = gm_futex(addr, 128, expected, timeout_ns);
    if (r != 0 && errno != EAGAIN && errno != ETIMEDOUT && errno != EINTR) return gm_io_error(errno);
    return 0;
}

GM_API int64_t gm_futex_wake(uint32_t *addr, uint32_t n) {
    /* FUTEX_WAKE_PRIVATE */
    (void)gm_futex(addr, 129, n > 0x7fffffffu ? 0x7fffffffu : n, -1);
    return 0;
}
#elif defined(__APPLE__)
extern int __ulock_wait(uint32_t op, void *addr, uint64_t value, uint32_t timeout_us);
extern int __ulock_wake(uint32_t op, void *addr, uint64_t wake_value);

GM_API int64_t gm_futex_wait(uint32_t *addr, uint32_t expected, int64_t timeout_ns) {
    gm_flush();
    uint64_t us = timeout_ns < 0 ? 0 : (uint64_t)timeout_ns / 1000 + 1;
    if (us > 0xffffffffu) us = 0xffffffffu;
    /* UL_COMPARE_AND_WAIT; a timeout of 0 means forever */
    __ulock_wait(1, addr, expected, (uint32_t)us);
    return 0;
}

GM_API int64_t gm_futex_wake(uint32_t *addr, uint32_t n) {
    /* UL_COMPARE_AND_WAIT | ULF_WAKE_ALL: one wake-up per call is not offered */
    (void)n;
    __ulock_wake(1 | 0x100, addr, 0);
    return 0;
}
#else
/* No futex: poll the word, sleeping a little between looks. */
GM_API int64_t gm_futex_wait(uint32_t *addr, uint32_t expected, int64_t timeout_ns) {
    gm_flush();
    int64_t waited = 0;
    while (__atomic_load_n(addr, __ATOMIC_ACQUIRE) == expected) {
        if (timeout_ns >= 0 && waited >= timeout_ns) break;
        struct timespec t = {0, 50000};
        nanosleep(&t, NULL);
        waited += 50000;
        if (waited >= 1000000) break; /* wake up spuriously now and then */
    }
    return 0;
}

GM_API int64_t gm_futex_wake(uint32_t *addr, uint32_t n) {
    (void)addr;
    (void)n;
    return 0;
}
#endif

GM_API uint32_t gm_cpu_count(void) {
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n < 1 ? 1 : (uint32_t)n;
}
#else
/* Windows: threads from _beginthreadex, the futex from WaitOnAddress. */

/* `detached` and `finished` are guarded by gm_rt_lock, as on other systems. */
#ifdef GM_SAFE
typedef struct { HANDLE t; void (*f)(gm_sptr); gm_sptr arg; int detached, finished; } gm_thread;
#else
typedef struct { HANDLE t; void (*f)(void *); void *arg; int detached, finished; } gm_thread;
#endif

/* The stack size of the threads the runtime starts (address space only: the pages are
 * committed as the stack grows). */
#define GM_THREAD_STACK_SIZE ((size_t)8 << 20)

static unsigned __stdcall gm_thread_main(void *p) {
    gm_thread_stack();
#ifdef GM_SAFE
    gm_safe_thread_begin();
#endif
    gm_thread *t = (gm_thread *)p;
#if defined(GM_NATIVE_CODE) && defined(GM_SAFE)
    /* A function of the native back end, which takes the pointer as two arguments. (Elsewhere C
     * passes such a struct in the same way.) */
    ((void (*)(uintptr_t, uint64_t))t->f)(t->arg.ptr, t->arg.cap);
#else
    t->f(t->arg);
#endif
    gm_fiber_pool_free();
#ifdef GM_SAFE
    gm_safe_thread_end();
#endif
    gm_rt_acquire();
    if (t->detached) {
        gm_rt_release();
        free(t);
    } else {
        t->finished = 1;
        gm_rt_release();
    }
    return 0;
}

/* The stack of the thread that runs the program's entry function: larger than a
 * typical process default, so deep recursion behaves alike on every host. */
#define GM_MAIN_STACK_SIZE ((size_t)64 << 20)

typedef struct { int (*f)(gm_node *); gm_node *cx; int status; } gm_main_call;

static unsigned __stdcall gm_main_thread(void *p) {
    gm_thread_stack();
#ifdef GM_SAFE
    gm_safe_thread_begin();
#endif
    gm_main_call *c = (gm_main_call *)p;
    c->status = c->f(c->cx);
    gm_fiber_pool_free();
#ifdef GM_SAFE
    gm_safe_thread_end();
#endif
    return 0;
}

/* Runs entry `f` under context `cx` on a thread of its own and returns its status;
 * on the calling thread if no such thread can be started. */
GM_API int gm_run_main(int (*f)(gm_node *), gm_node *cx) {
    /* Standard streams carry bytes: no newline translation, no end-of-file character. */
    _setmode(0, _O_BINARY);
    _setmode(1, _O_BINARY);
    _setmode(2, _O_BINARY);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    DWORD mode;
    if (GetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), &mode)) SetConsoleOutputCP(CP_UTF8);
    gm_main_call c = {f, cx, 0};
    uintptr_t h = _beginthreadex(NULL, (unsigned)GM_MAIN_STACK_SIZE, gm_main_thread, &c,
                                 STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (h == 0) {
        gm_main_thread(&c);
        return gm_finish_main(c.status);
    }
    WaitForSingleObject((HANDLE)h, INFINITE);
    CloseHandle((HANDLE)h);
    return gm_finish_main(c.status);
}

/* A thread's handle names it in this table (see gm_table). */
static gm_table gm_threads;

#ifdef GM_SAFE
GM_API int64_t gm_thread_spawn(gm_sptr f, gm_sptr arg) {
    void *entry = gm_safe_check_fn(f, 0, NULL, 0, 0);
    __atomic_store_n(&gm_safe_threaded, 1, __ATOMIC_SEQ_CST);
    gm_thread *t = (gm_thread *)malloc(sizeof *t);
    if (t == NULL) return gm_io_error(ENOMEM);
    t->f = (void (*)(gm_sptr))entry;
    t->arg = arg;
#else
GM_API int64_t gm_thread_spawn(void *f, void *arg) {
    gm_thread *t = (gm_thread *)malloc(sizeof *t);
    if (t == NULL) return gm_io_error(ENOMEM);
    t->f = (void (*)(void *))f;
    t->arg = arg;
#endif
    t->detached = t->finished = 0;
    int64_t h = gm_table_add(&gm_threads, t);
    if (h == 0) {
        free(t);
        return gm_io_error(ENOMEM);
    }
    uintptr_t th = _beginthreadex(NULL, (unsigned)GM_THREAD_STACK_SIZE, gm_thread_main, t,
                                  STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (th == 0) {
        int e = errno;
        gm_rt_acquire();
        gm_table_take(&gm_threads, h);
        gm_rt_release();
        free(t);
        return gm_io_error(e);
    }
    t->t = (HANDLE)th;
    return h;
}

/* Takes the thread of handle h out of the table; NULL if h is not the handle of a live thread. */
static gm_thread *gm_thread_take(int64_t h) {
    gm_rt_acquire();
    gm_thread *t = (gm_thread *)gm_table_take(&gm_threads, h);
    gm_rt_release();
    return t;
}

GM_API int64_t gm_thread_join(int64_t h) {
    gm_flush();
    gm_thread *t = gm_thread_take(h);
    if (t == NULL) return gm_io_error(EBADF);
    WaitForSingleObject(t->t, INFINITE);
    CloseHandle(t->t);
    free(t);
    return 0;
}

GM_API int64_t gm_thread_detach(int64_t h) {
    gm_rt_acquire();
    gm_thread *t = (gm_thread *)gm_table_take(&gm_threads, h);
    if (t == NULL) {
        gm_rt_release();
        return gm_io_error(EBADF);
    }
    int done = t->finished;
    t->detached = 1;
    HANDLE th = t->t;
    gm_rt_release();
    /* Closing the handle does not stop the thread; it only gives up the right to join it. */
    CloseHandle(th);
    if (done) free(t);
    return 0;
}

GM_API void gm_thread_yield(void) { SwitchToThread(); }

GM_API int64_t gm_futex_wait(uint32_t *addr, uint32_t expected, int64_t timeout_ns) {
    DWORD ms = INFINITE;
    if (timeout_ns >= 0) {
        int64_t m = timeout_ns / 1000000 + (timeout_ns % 1000000 != 0);
        ms = m >= (int64_t)INFINITE ? INFINITE - 1 : (DWORD)m;
    }
    WaitOnAddress((volatile VOID *)addr, &expected, sizeof expected, ms);
    return 0;
}

GM_API int64_t gm_futex_wake(uint32_t *addr, uint32_t n) {
    if (n == 1) WakeByAddressSingle((PVOID)addr);
    else if (n > 64) WakeByAddressAll((PVOID)addr);
    else for (uint32_t i = 0; i < n; i++) WakeByAddressSingle((PVOID)addr);
    return 0;
}

GM_API uint32_t gm_cpu_count(void) {
    DWORD n = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    return n < 1 ? 1 : (uint32_t)n;
}
#endif

GM_API void gm_sys_write(int32_t fd, const void *p, size_t n) {
    if (fd == 2) gm_write_err((const uint8_t *)p, n);
    else gm_write_out((const uint8_t *)p, n);
}

/* Whether standard stream `fd` (0, 1 or 2) is a terminal, and its size: columns << 32 | rows,
 * 0 for a terminal whose size is unknown, -1 for anything else (a file, a pipe, nothing). */
#if defined(GM_WASI)
GM_API int64_t gm_term_size(int32_t fd) { return isatty(fd) ? 0 : -1; }
#elif !defined(_WIN32)
GM_API int64_t gm_term_size(int32_t fd) {
    if (!isatty(fd)) return -1;
    struct winsize w;
    if (ioctl(fd, TIOCGWINSZ, &w) != 0 || w.ws_col == 0 || w.ws_row == 0) return 0;
    return (int64_t)w.ws_col << 32 | (int64_t)w.ws_row;
}
#else
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
/* A console output stream also gets virtual-terminal processing, so that the escape sequences
 * of colors and cursor movement work rather than print. */
GM_API int64_t gm_term_size(int32_t fd) {
    HANDLE h = GetStdHandle(fd == 0 ? STD_INPUT_HANDLE : fd == 2 ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
    DWORD mode;
    if (h == NULL || h == INVALID_HANDLE_VALUE || !GetConsoleMode(h, &mode)) return -1;
    if (fd != 0 && !(mode & ENABLE_VIRTUAL_TERMINAL_PROCESSING)) SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    CONSOLE_SCREEN_BUFFER_INFO info;
    if (!GetConsoleScreenBufferInfo(fd == 0 ? GetStdHandle(STD_OUTPUT_HANDLE) : h, &info)) return 0;
    int64_t cols = info.srWindow.Right - info.srWindow.Left + 1, rows = info.srWindow.Bottom - info.srWindow.Top + 1;
    return cols < 1 || rows < 1 ? 0 : cols << 32 | rows;
}
#endif

#ifndef GM_WASI
GM_API int gm_run_main_fibers(int (*f)(gm_node *), gm_node *cx) { return gm_run_main(f, cx); }
#endif

#endif /* GM_FREESTANDING */

