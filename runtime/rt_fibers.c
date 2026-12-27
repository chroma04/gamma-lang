/* ---- fibers ---------------------------------------------------------------------------- */

static GM_TLS gm_fiber *gm_fiber_pool;
#ifdef GM_FREESTANDING
#ifndef GM_MAX_FIBERS
#define GM_MAX_FIBERS 32
#endif
static gm_fiber gm_fiber_slab[GM_MAX_FIBERS];
static size_t gm_fiber_slab_used;
#endif

#ifdef GM_SAFE
#ifdef GM_FREESTANDING
static gm_fiber *gm_fiber_at(uintptr_t id) {
    return id - 1 < gm_fiber_slab_used ? &gm_fiber_slab[id - 1] : NULL;
}

GM_API bool gm_safe_unlent(gm_cap *c, uintptr_t a, size_t len) {
    if (a < c->lo || a - c->lo > c->orig_size || len > c->orig_size - (a - c->lo)) return false;
    for (size_t i = 0; i < gm_fiber_slab_used; i++) {
        gm_fiber *fb = &gm_fiber_slab[i];
        if (fb->safe_lent != 0 && gm_safe_live(fb->safe_lent) == c && a < (uintptr_t)fb->safe_stack + fb->safe_stack_len &&
            (uintptr_t)fb->safe_stack < a + len) return false;
    }
    return true;
}

/* Without a heap, a fiber runs on the memory that the program gave it, which the program
 * must leave alone until the fiber's `with` has ended. */
static uint8_t *gm_fiber_lend(gm_fiber *fb, gm_sptr stack, size_t len, const char *file, uint32_t line, uint32_t col) {
    gm_cap *c = gm_safe_check_w(stack, len, file, line, col);
    fb->safe_lent = stack.cap;
    fb->safe_stack = (uint8_t *)stack.ptr;
    fb->safe_stack_len = len;
    c->gen_flags |= GM_CAP_LENT;
    c->r_size = c->w_size = 0;
    return fb->safe_stack;
}

static void gm_fiber_unlend(gm_fiber *fb) {
    uint64_t h = fb->safe_lent;
    fb->safe_lent = 0;
    gm_cap *c = gm_safe_live(h);
    if (c == NULL) return;
    if (c->aux != NULL) gm_safe_clear_aux(c->aux, (size_t)((uintptr_t)fb->safe_stack - c->lo), fb->safe_stack_len);
    for (size_t i = 0; i < gm_fiber_slab_used; i++) {
        if (gm_fiber_slab[i].safe_lent == h) return;
    }
    c->gen_flags &= ~(uint64_t)GM_CAP_LENT;
    c->r_size = c->w_size = c->orig_size;
}
#else
/* The records of all fibers by number, and those that no thread keeps (guarded by
 * gm_rt_lock). They are never freed: a continuation may outlive its fiber's thread. */
#define GM_FIBER_CHUNK_BITS 10
static gm_fiber **gm_fiber_chunks[4096];
static size_t gm_fiber_count;
static gm_fiber *gm_fiber_spare;

static gm_fiber *gm_fiber_at(uintptr_t id) {
    if (id - 1 >= __atomic_load_n(&gm_fiber_count, __ATOMIC_ACQUIRE)) return NULL;
    return gm_fiber_chunks[(id - 1) >> GM_FIBER_CHUNK_BITS][(id - 1) & ((1u << GM_FIBER_CHUNK_BITS) - 1)];
}

static gm_fiber *gm_fiber_record(void) {
    gm_rt_acquire();
    gm_fiber *fb = gm_fiber_spare;
    if (fb != NULL) {
        gm_fiber_spare = fb->pool_next;
        gm_rt_release();
        return fb;
    }
    size_t i = gm_fiber_count, chunk = i >> GM_FIBER_CHUNK_BITS;
    if (chunk < sizeof gm_fiber_chunks / sizeof gm_fiber_chunks[0]) {
        if (gm_fiber_chunks[chunk] == NULL) gm_fiber_chunks[chunk] = (gm_fiber **)calloc((size_t)1 << GM_FIBER_CHUNK_BITS, sizeof(gm_fiber *));
        if (gm_fiber_chunks[chunk] != NULL) fb = (gm_fiber *)calloc(1, sizeof *fb);
    }
    if (fb != NULL) {
        fb->safe_id = i + 1;
        gm_fiber_chunks[chunk][i & ((1u << GM_FIBER_CHUNK_BITS) - 1)] = fb;
        __atomic_store_n(&gm_fiber_count, i + 1, __ATOMIC_RELEASE);
    }
    gm_rt_release();
    return fb;
}

/* What the checks of a Safe build add to the frames on a fiber's stack, about. */
#define GM_SAFE_STACK_EXTRA 8192

/* A fiber runs on memory of its own, as large as what the program gave it: return addresses
 * must not be in memory that the program can write, or free. The record keeps it for the
 * next fiber. */
static uint8_t *gm_fiber_own_stack(gm_fiber *fb, size_t *len) {
    size_t need = *len < SIZE_MAX - GM_SAFE_STACK_EXTRA ? *len + GM_SAFE_STACK_EXTRA : *len;
    if (fb->safe_stack_len < need) {
        free(fb->safe_stack);
        fb->safe_stack = (uint8_t *)malloc(need);
        fb->safe_stack_len = fb->safe_stack != NULL ? need : 0;
    }
    *len = need;
    return fb->safe_stack;
}
#endif
#endif

#ifndef GM_FREESTANDING
/* Frees the records the calling thread keeps for its next fibers, as it ends. */
static void gm_fiber_pool_free(void) {
    while (gm_fiber_pool != NULL) {
        gm_fiber *fb = gm_fiber_pool;
        gm_fiber_pool = fb->pool_next;
#ifdef GM_SAFE
        free(fb->safe_stack);
        fb->safe_stack = NULL;
        fb->safe_stack_len = 0;
        gm_rt_acquire();
        fb->pool_next = gm_fiber_spare;
        gm_fiber_spare = fb;
        gm_rt_release();
#else
        free(fb);
#endif
    }
}
#endif

GM_API _Noreturn void gm_stack_overflow(void) {
    gm_overflowing = 1;
    const char *msg = gm_cur_fiber ? "stack overflow on a fiber stack" : "stack overflow";
    /* In Debug builds, the call that overflowed is the last one the caller recorded. */
    gm_bt *b = gm_bt_top;
    if (b != NULL && b->file != NULL) gm_trap(msg, b->file, b->line, b->col);
    gm_trap(msg, NULL, 0, 0);
}

GM_API _Noreturn void gm_frame_overflow(const char *name, uint64_t bytes) {
    char m[256];
    snprintf(m, sizeof m, "stack overflow: `%s` needs a frame of %llu bytes", name, (unsigned long long)bytes);
    gm_bt *b = gm_bt_top;
    if (b != NULL && b->file != NULL) gm_trap(m, b->file, b->line, b->col);
    gm_trap(m, NULL, 0, 0);
}

/* The space kept below a thread's limit for reporting the overflow. */
#define GM_THREAD_STACK_RESERVE ((size_t)256 << 10)

#if defined(_WIN32) && !defined(GM_NO_FRAME_PROBES)
/* A fault just below a thread's stack limit, an access violation with the stack pointer
 * below the running stack's limit, or the system's own stack overflow exception is the
 * trap this is for; any other exception gets the default action. */
static LONG CALLBACK gm_veh(PEXCEPTION_POINTERS ep) {
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code == EXCEPTION_STACK_OVERFLOW) gm_stack_overflow();
#ifdef GM_SAFE_C_HEAP
    /* (The heap's own memory may be just below a stack.) */
    if (gm_heap_probe == GM_HEAP_ASKS_VALID) return EXCEPTION_CONTINUE_SEARCH;
    if (gm_heap_probe == GM_HEAP_ASKS_SIZE && code == EXCEPTION_ACCESS_VIOLATION) {
        gm_heap_probe = GM_HEAP_FAILED;
        *ep->ContextRecord = *gm_heap_back;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
#endif
    if (code == EXCEPTION_ACCESS_VIOLATION && ep->ExceptionRecord->NumberParameters >= 2) {
        uintptr_t a = (uintptr_t)ep->ExceptionRecord->ExceptionInformation[1];
        uintptr_t limit = gm_thread_stack_limit;
#if defined(__aarch64__) || defined(_M_ARM64)
        uintptr_t sp = (uintptr_t)ep->ContextRecord->Sp;
#else
        uintptr_t sp = (uintptr_t)ep->ContextRecord->Rsp;
#endif
        if (limit != 0 && a < limit && a + GM_THREAD_STACK_RESERVE + ((uintptr_t)1 << 20) >= limit)
            gm_stack_overflow();
        if (gm_stack_limit != 0 && sp < gm_stack_limit) gm_stack_overflow();
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

static INIT_ONCE gm_veh_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK gm_veh_install(PINIT_ONCE o, PVOID p, PVOID *c) {
    (void)o; (void)p; (void)c;
    AddVectoredExceptionHandler(1, gm_veh);
    return TRUE;
}

/* Keeps room on the calling thread's stack for gm_veh to report an overflow, and installs
 * the handler once per process. */
static void gm_overflow_handler(void) {
    ULONG guarantee = 64 << 10;
    SetThreadStackGuarantee(&guarantee);
    InitOnceExecuteOnce(&gm_veh_once, gm_veh_install, NULL, NULL);
}
#elif !defined(GM_NO_FRAME_PROBES)
#if defined(__APPLE__)
#include <sys/ucontext.h>
#else
#include <ucontext.h>
#endif
/* The stack pointer of the interrupted code, or 0 where it is not known. */
static uintptr_t gm_fault_sp(void *uc) {
    ucontext_t *u = uc;
#if defined(__linux__) && defined(__x86_64__)
    return (uintptr_t)u->uc_mcontext.gregs[REG_RSP];
#elif defined(__linux__) && defined(__aarch64__)
    return (uintptr_t)u->uc_mcontext.sp;
#elif defined(__linux__) && defined(__s390x__)
    return (uintptr_t)u->uc_mcontext.gregs[15];
#elif defined(__linux__) && defined(__arm__)
    return (uintptr_t)u->uc_mcontext.arm_sp;
#elif defined(__linux__) && defined(__riscv)
    return (uintptr_t)u->uc_mcontext.__gregs[2];
#elif defined(__APPLE__) && defined(__x86_64__)
    return (uintptr_t)u->uc_mcontext->__ss.__rsp;
#elif defined(__APPLE__) && defined(__aarch64__)
    return (uintptr_t)u->uc_mcontext->__ss.__sp;
#else
    (void)u;
    return 0;
#endif
}

/* A fault just below a thread's stack limit is an overflow that a function's prologue
 * hit before its stack check ran (compilers probe each page of a large frame), and so is
 * any fault while the stack pointer is below the limit (a frame so large that it skipped
 * the guard pages, with the check inlined after the frame was allocated): report it as
 * the trap it is. Any other fault gets the default action. */
static void gm_segv(int sig, siginfo_t *si, void *uc) {
    uintptr_t a = (uintptr_t)si->si_addr;
    uintptr_t limit = gm_thread_stack_limit;
    uintptr_t sp = gm_fault_sp(uc);
    if (limit != 0 && a < limit && a + GM_THREAD_STACK_RESERVE + ((uintptr_t)1 << 20) >= limit)
        gm_stack_overflow();
    /* The running stack may be a fiber's, whose limit is its own. */
    if (gm_stack_limit != 0 && sp != 0 && sp < gm_stack_limit) gm_stack_overflow();
    signal(sig, SIG_DFL);
}

static void gm_overflow_install(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = gm_segv;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);
}

/* The calling thread's alternate stack, released when the thread ends. */
static pthread_key_t gm_altstack_key;
static bool gm_altstack_keyed;

static void gm_altstack_free(void *sp) {
    stack_t ss;
    memset(&ss, 0, sizeof ss);
    ss.ss_flags = SS_DISABLE;
    sigaltstack(&ss, NULL);
    free(sp);
}

static void gm_altstack_init(void) {
    gm_overflow_install();
    gm_altstack_keyed = pthread_key_create(&gm_altstack_key, gm_altstack_free) == 0;
}

/* Gives the calling thread a stack for gm_segv, and installs it once per process. */
static void gm_overflow_handler(void) {
    static pthread_once_t once = PTHREAD_ONCE_INIT;
    pthread_once(&once, gm_altstack_init);
    if (!gm_altstack_keyed || pthread_getspecific(gm_altstack_key) != NULL) return;
    size_t size = (size_t)64 << 10;
    stack_t ss;
    ss.ss_sp = malloc(size);
    ss.ss_size = size;
    ss.ss_flags = 0;
    if (ss.ss_sp == NULL) return;
    if (sigaltstack(&ss, NULL) != 0) {
        free(ss.ss_sp);
    } else if (pthread_setspecific(gm_altstack_key, ss.ss_sp) != 0) {
        gm_altstack_free(ss.ss_sp);
    }
}
#endif

GM_API void gm_thread_stack(void) {
    uintptr_t low = 0;
    size_t size = 0;
#if defined(GM_FREESTANDING)
    /* The program's stack is its own; no limit is known. */
#elif defined(GM_WASI)
    /* The module's stack, as the linker laid it out (first in memory, so that running off its
     * end is an out-of-bounds access). It may start at address 0. */
    low = (uintptr_t)&__stack_low;
    size = (size_t)(&__stack_high - &__stack_low);
    gm_thread_stack_limit = size > 2 * GM_THREAD_STACK_RESERVE ? low + GM_THREAD_STACK_RESERVE : 0;
    gm_stack_limit = gm_thread_stack_limit;
    return;
#elif defined(__APPLE__)
    pthread_t me = pthread_self();
    size = pthread_get_stacksize_np(me);
    low = (uintptr_t)pthread_get_stackaddr_np(me) - size;
#elif defined(_WIN32)
    ULONG_PTR lo, hi;
    GetCurrentThreadStackLimits(&lo, &hi);
    low = (uintptr_t)lo;
    size = (size_t)(hi - lo);
#elif defined(__linux__)
    pthread_attr_t a;
    void *addr;
    if (pthread_getattr_np(pthread_self(), &a) == 0) {
        if (pthread_attr_getstack(&a, &addr, &size) == 0) low = (uintptr_t)addr;
        pthread_attr_destroy(&a);
    }
#endif
    /* Without a known stack (other systems), nothing is checked. */
    gm_thread_stack_limit = low != 0 && size > 2 * GM_THREAD_STACK_RESERVE ? low + GM_THREAD_STACK_RESERVE : 0;
    gm_stack_limit = gm_thread_stack_limit;
#ifndef GM_NO_FRAME_PROBES
    if (gm_thread_stack_limit != 0) gm_overflow_handler();
#endif
}

/* AddressSanitizer keeps the bounds of the running stack: each switch between a fiber and
 * the code that runs it must tell it of the stack that runs next, and the code that runs
 * after the switch must confirm it, or it takes frames on the other stack for overflows of
 * this one and reports errors that are not there. `fake` keeps the fake stack (of frames
 * moved off the real one, for use-after-return checks) of the code that switches away
 * while it does not run. A fiber learns the bounds of the stack it returns to from the
 * switch that started or resumed it. */
#ifdef GM_ASAN
void __sanitizer_start_switch_fiber(void **fake_stack_save, const void *bottom, size_t size);
void __sanitizer_finish_switch_fiber(void *fake_stack_save, const void **bottom_old, size_t *size_old);
#endif

/* Before switching from the code that runs `fb` to `fb`. */
static inline void gm_asan_to_fiber(gm_fiber *fb, void **fake) {
#ifdef GM_ASAN
    __sanitizer_start_switch_fiber(fake, fb->stack_lo, fb->stack_len);
#else
    (void)fb, (void)fake;
#endif
}

/* After switching back from a fiber. */
static inline void gm_asan_from_fiber(void *fake) {
#ifdef GM_ASAN
    __sanitizer_finish_switch_fiber(fake, NULL, NULL);
#else
    (void)fake;
#endif
}

/* Before `fb` switches back to the code that ran it; `fake` is NULL if it never runs again. */
static inline void gm_asan_leave_fiber(gm_fiber *fb, void **fake) {
#ifdef GM_ASAN
    __sanitizer_start_switch_fiber(fake, fb->from_lo, fb->from_len);
#else
    (void)fb, (void)fake;
#endif
}

/* After `fb` starts or is resumed; `fake` is NULL when it starts. */
static inline void gm_asan_enter_fiber(gm_fiber *fb, void *fake) {
#ifdef GM_ASAN
    __sanitizer_finish_switch_fiber(fake, &fb->from_lo, &fb->from_len);
#else
    (void)fb, (void)fake;
#endif
}

/* Makes `fb` (NULL: the thread's own stack) the running stack. */
static void gm_set_cur_fiber(gm_fiber *fb) {
    gm_cur_fiber = fb;
    gm_stack_limit = fb ? fb->limit : gm_thread_stack_limit;
}

static void gm_fiber_entry(gm_fiber *fb) {
    gm_asan_enter_fiber(fb, NULL);
    fb->start(fb);
    gm_fiber_finish(fb);
}

#ifdef GM_SAFE
GM_API gm_fiber *gm_fiber_new(gm_with *w, gm_sptr stack_sptr, size_t len, void (*start)(gm_fiber *), size_t arg_size,
                              const char *file, uint32_t line, uint32_t col) {
    if (gm_checks && len < GM_MIN_STACK) {
        char msg[128];
        snprintf(msg, sizeof msg, "a fiber stack needs at least %d bytes (`@min_stack`), but this one has %llu",
                 GM_MIN_STACK, (unsigned long long)len);
        gm_trap(msg, file, line, col);
    }
    (void)gm_safe_check_w(stack_sptr, len, file, line, col);
#else
GM_API gm_fiber *gm_fiber_new(gm_with *w, uint8_t *stack, size_t len, void (*start)(gm_fiber *), size_t arg_size,
                              const char *file, uint32_t line, uint32_t col) {
    if (gm_checks && len < GM_MIN_STACK) {
        char msg[128];
        snprintf(msg, sizeof msg, "a fiber stack needs at least %d bytes (`@min_stack`), but this one has %llu",
                 GM_MIN_STACK, (unsigned long long)len);
        gm_trap(msg, file, line, col);
    }
#endif
    gm_fiber *fb = gm_fiber_pool;
    if (fb != NULL) {
        gm_fiber_pool = fb->pool_next;
    } else {
#ifdef GM_FREESTANDING
        /* The fibers' records come from a static slab; their stacks are the program's. */
        if (gm_fiber_slab_used < GM_MAX_FIBERS) {
            fb = &gm_fiber_slab[gm_fiber_slab_used++];
#ifdef GM_SAFE
            fb->safe_id = gm_fiber_slab_used;
#endif
        }
#elif defined(GM_SAFE)
        fb = gm_fiber_record();
#else
        fb = (gm_fiber *)calloc(1, sizeof *fb);
#endif
        if (fb == NULL) gm_trap("out of memory creating a fiber", file, line, col);
    }
    uintptr_t epoch = fb->epoch + 1;
#ifdef GM_SAFE
    uintptr_t id = fb->safe_id;
    uint8_t *stack = fb->safe_stack;
    size_t stack_len = fb->safe_stack_len;
    memset(fb, 0, sizeof *fb);
    fb->safe_id = id;
    fb->safe_stack = stack;
    fb->safe_stack_len = stack_len;
#ifdef GM_FREESTANDING
    stack = gm_fiber_lend(fb, stack_sptr, len, file, line, col);
#else
    stack = gm_fiber_own_stack(fb, &len);
    if (stack == NULL) gm_trap("out of memory creating a fiber", file, line, col);
#endif
#else
    memset(fb, 0, sizeof *fb);
#endif
    fb->epoch = epoch;
    fb->owner = w;
    fb->start = start;
    fb->state = GM_FB_NEW;
    fb->own_next = w->owned;
    w->owned = fb;
    uintptr_t top = ((uintptr_t)stack + len) & ~(uintptr_t)15;
    if (arg_size > 0) {
        top = (top - arg_size) & ~(uintptr_t)15;
        fb->arg = stack + (top - (uintptr_t)stack);
    }
    fb->limit = (uintptr_t)stack + GM_STACK_RESERVE;
    fb->sp = gm_ctx_init(top, top - (uintptr_t)stack, fb);
#ifdef GM_ASAN
    fb->stack_lo = stack;
    fb->stack_len = len;
#endif
    return fb;
}

static void gm_susp_link(gm_with *w, gm_fiber *fb) {
    fb->state = GM_FB_SUSPENDED;
    fb->susp_with = w;
    fb->susp_prev = NULL;
    fb->susp_next = w->suspended;
    if (w->suspended) w->suspended->susp_prev = fb;
    w->suspended = fb;
    w->nsuspended++;
}

static void gm_susp_unlink(gm_with *w, gm_fiber *fb) {
    if (fb->susp_prev) fb->susp_prev->susp_next = fb->susp_next;
    else w->suspended = fb->susp_next;
    if (fb->susp_next) fb->susp_next->susp_prev = fb->susp_prev;
    fb->susp_next = fb->susp_prev = NULL;
    fb->susp_with = NULL;
    fb->state = GM_FB_RUNNING;
    w->nsuspended--;
}

static gm_cont gm_cont_of(gm_fiber *fb) {
#ifdef GM_SAFE
    return (gm_cont){fb->safe_id, fb->epoch};
#else
    return (gm_cont){fb, fb->epoch};
#endif
}

GM_API gm_cont gm_fiber_cont(gm_with *w, gm_fiber *fb) {
    fb->epoch++;
    gm_susp_link(w, fb);
    return gm_cont_of(fb);
}

GM_API void gm_with_go(gm_with *w, gm_fiber *fb) {
    gm_fiber *me = gm_cur_fiber;
    gm_bt *bt = gm_bt_top;
#ifdef GM_SAFE
    gm_safe_frame_cap *saved_caps = gm_safe_stack_top;
    gm_safe_stack_top = fb->safe_caps;
#endif
    gm_set_cur_fiber(fb);
    if (!fb->started) fb->bt = bt;
    gm_bt_top = fb->bt;
    fb->state = GM_FB_RUNNING;
    fb->started = 1;
    w->event = 0;
    void *fake = NULL;
    gm_asan_to_fiber(fb, &fake);
    gm_rt_switch(&w->driver_sp, fb->sp, NULL);
    gm_asan_from_fiber(fake);
    fb->bt = gm_bt_top;
    gm_bt_top = bt;
#ifdef GM_SAFE
    fb->safe_caps = gm_safe_stack_top;
    gm_safe_stack_top = saved_caps;
#endif
    gm_set_cur_fiber(me);
}

GM_API void gm_with_clause(gm_with *w) {
    gm_fiber *fb = w->event_fiber;
    fb->thunk(fb->req, gm_cont_of(fb));
}

GM_API void gm_ctl_perform(gm_with *w, gm_clause_thunk thunk, void *req, void *res) {
    gm_fiber *fb = gm_cur_fiber;
    if (fb == NULL || w == NULL) gm_trap("internal error: a `ctl` operation performed outside a fiber", NULL, 0, 0);
    fb->thunk = thunk;
    fb->req = req;
    fb->res = res;
    fb->epoch++;
    gm_susp_link(w, fb);
    w->event = GM_EV_PERFORM;
    w->event_fiber = fb;
    void *fake = NULL;
    gm_asan_leave_fiber(fb, &fake);
    gm_rt_switch(&fb->sp, w->driver_sp, NULL);
    gm_asan_enter_fiber(fb, fake);
    if (fb->cancel) {
        fb->cancel = 0;
        gm_unw.kind = GM_CANCEL;
        gm_unw.frame = NULL;
        gm_unw.label = 0;
        gm_unw.is_err = 0;
    }
}

GM_API _Noreturn void gm_fiber_finish(gm_fiber *fb) {
    gm_with *w = fb->owner;
#ifdef GM_SAFE
    gm_safe_stack_pop(NULL);
#ifdef GM_FREESTANDING
    gm_fiber_unlend(fb);
#endif
#endif
    fb->state = GM_FB_DONE;
    w->event = GM_EV_DONE;
    w->event_fiber = fb;
    gm_asan_leave_fiber(fb, NULL);
    gm_rt_switch(&fb->sp, w->driver_sp, NULL);
    __builtin_trap();
}

/* Checks continuation *k for consumption by a clause of `w` and takes it off w's list. */
static gm_fiber *gm_cont_take(gm_with *w, const void *k, const char *file, uint32_t line, uint32_t col) {
    gm_cont c;
    memcpy(&c, k, sizeof c);
#ifdef GM_SAFE
    gm_fiber *fb = gm_fiber_at(c.fiber);
#else
    gm_fiber *fb = c.fiber;
#endif
    if (fb == NULL || fb->epoch != c.epoch || fb->state != GM_FB_SUSPENDED) {
        gm_trap("this continuation was already consumed (§14.2)", file, line, col);
    }
    if (fb->susp_with != w) {
        gm_trap("a continuation can be consumed only by a clause of the `with` that produced it (§14.2)", file, line,
                col);
    }
    gm_susp_unlink(w, fb);
    return fb;
}

GM_API void *gm_resume(gm_with *w, const void *k, const char *file, uint32_t line, uint32_t col) {
    gm_fiber *fb = gm_cont_take(w, k, file, line, col);
    w->next = fb;
    return fb->res;
}

/* Cancels fiber `fb` (no longer on any list): it unwinds to its base, running its defers. */
static void gm_cancel(gm_with *w, gm_fiber *fb, const char *file, uint32_t line, uint32_t col) {
    if (!fb->started) {
        fb->state = GM_FB_DONE;
#if defined(GM_SAFE) && defined(GM_FREESTANDING)
        gm_fiber_unlend(fb);
#endif
        return;
    }
    gm_unwind saved = gm_unw;
    gm_unw.kind = GM_NONE;
    fb->cancel = 1;
    gm_with_go(w, fb);
    if (w->event != GM_EV_DONE) {
        gm_trap("a `ctl` operation was performed while a fiber was being discarded", file, line, col);
    }
    /* An exit started by a deferred statement of the fiber goes on; otherwise the code
     * that discarded the fiber continues. */
    if (gm_unw.kind == GM_CANCEL || gm_unw.kind == GM_NONE) gm_unw = saved;
}

GM_API void gm_cancel_cont(gm_with *w, const void *k, const char *file, uint32_t line, uint32_t col) {
    gm_fiber *fb = gm_cont_take(w, k, file, line, col);
    gm_cancel(w, fb, file, line, col);
}

GM_API void gm_with_end(gm_with *w, bool crossing, const char *file, uint32_t line, uint32_t col) {
    if (gm_unw.kind != GM_EXIT) {
        if (crossing) {
            gm_unwind saved = gm_unw;
            while (w->suspended) {
                gm_fiber *fb = w->suspended;
                gm_susp_unlink(w, fb);
                gm_cancel(w, fb, file, line, col);
            }
            gm_unw = saved;
        } else if (w->nsuspended > 0) {
            char msg[96];
            snprintf(msg, sizeof msg, "with completed while %u fiber%s suspended", (unsigned)w->nsuspended,
                     w->nsuspended == 1 ? " is" : "s are");
            gm_trap(msg, file, line, col);
        }
    }
    while (w->owned) {
        gm_fiber *fb = w->owned;
        w->owned = fb->own_next;
#ifdef GM_SAFE
        gm_safe_frame_cap *cur = fb->safe_caps;
        while (cur != NULL) {
            gm_safe_frame_cap *prev = cur->prev;
            gm_safe_cap_revoke(cur->cap);
            cur = prev;
        }
        fb->safe_caps = NULL;
#ifdef GM_FREESTANDING
        gm_fiber_unlend(fb);
#endif
#endif
        fb->state = GM_FB_DONE;
        fb->pool_next = gm_fiber_pool;
        gm_fiber_pool = fb;
    }
}
