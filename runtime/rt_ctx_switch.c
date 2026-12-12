/* ---- handler contexts and non-local exits ---------------------------------------------- */

GM_API gm_node *gm_find_outer(gm_node *cx, uint32_t eff) {
    for (; cx; cx = cx->next) {
        if (cx->eff == eff) return cx;
    }
    return NULL;
}

/* Whether `target` is the function lexically containing the code of frame `fr`. */
static bool gm_lexically_same(gm_frame *fr, gm_frame *target) {
    for (;;) {
        if (fr == target) return true;
        if (!fr->clause_lit || !fr->up) return false;
        fr = fr->up;
    }
}

GM_API bool gm_errdefer_runs(gm_frame *fr) {
    switch (gm_unw.kind) {
    case GM_RETURN: return gm_lexically_same(fr, gm_unw.frame) ? gm_unw.is_err : true;
    case GM_BREAK: case GM_CONTINUE: return !gm_lexically_same(fr, gm_unw.frame);
    case GM_EXIT: case GM_CANCEL: return true;
    default: return false;
    }
}

/* ---- context switching ------------------------------------------------------------------
 *
 * gm_rt_switch(&save, to, arg) saves the callee-saved registers on the current stack, stores
 * the stack pointer in `save`, loads `to` as the stack pointer, restores the registers saved
 * there and returns into that context. A new fiber's stack is prepared so that the switch
 * "returns" into gm_rt_fiber_tramp, which calls gm_fiber_entry(fiber).
 * gm_ctx_init(top, len, fiber) prepares that context on the `len` bytes of stack that end
 * at `top`.
 */

static void gm_fiber_entry(gm_fiber *fb);

#if defined(__FILC__)
/* Fil-C compiles no assembly that switches stacks; it provides ucontext instead, and
 * runs each context on a stack it allocates itself (the stack given to makecontext only
 * tells its size). A saved context is then a gm_filc_ctx: a ucontext and the fiber it
 * starts. Fil-C saves only into the context that is running (or a new one), so each
 * execution keeps one context object, `gm_filc_running` while it runs. */
#include <ucontext.h>
typedef struct { ucontext_t uc; gm_fiber *fb; } gm_filc_ctx;
static GM_TLS gm_fiber *gm_filc_starting;
/* The context running now; NULL on the thread's own stack before its first switch. */
static GM_TLS gm_filc_ctx *gm_filc_running;

static void gm_filc_entry(void) { gm_fiber_entry(gm_filc_starting); }

static void *gm_rt_switch(void **save, void *to, void *arg) {
    gm_filc_ctx *me = gm_filc_running;
    if (me == NULL) {
        me = (gm_filc_ctx *)calloc(1, sizeof *me);
        if (me == NULL) gm_trap("out of memory switching fibers", NULL, 0, 0);
    }
    *save = me;
    gm_filc_ctx *t = (gm_filc_ctx *)to;
    gm_filc_starting = t->fb;
    gm_filc_running = t;
    swapcontext(&me->uc, &t->uc);
    gm_filc_running = me;
    return arg;
}

static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    (void)top;
    gm_filc_ctx *c = (gm_filc_ctx *)calloc(1, sizeof *c);
    if (c == NULL || getcontext(&c->uc) != 0) gm_trap("out of memory creating a fiber", NULL, 0, 0);
    c->fb = fb;
    c->uc.uc_stack.ss_sp = c;
    c->uc.uc_stack.ss_size = len;
    c->uc.uc_link = NULL;
    makecontext(&c->uc, gm_filc_entry, 0);
    return c;
}
#elif defined(GM_WASI)
/* WebAssembly cannot switch stacks: its call stack is out of the program's reach. The
 * compiler therefore runs Binaryen's Asyncify transformation over a WASI module that
 * switches (one that calls the asyncify.* imports below), which makes every function that
 * may be on the stack during a switch able to save its state and return ("unwind"), and
 * to be called again and resume from that state ("rewind").
 *
 * A context is the C (shadow) stack of the program or of a fiber, which stays where it is
 * in linear memory, plus the state Asyncify saves for its frames. gm_wasi_drive, at the
 * bottom of the real call stack, runs one context at a time. gm_rt_switch saves the
 * shadow stack pointer and starts an unwind, which returns through every frame of the
 * running context to gm_wasi_drive. That then rewinds the context switched to by calling
 * the function at its base again (the program's entry, or gm_fiber_entry), which returns
 * into the gm_rt_switch call that suspended it; a new fiber's context is simply started.
 *
 * The saved state of a context goes onto its own stack, below the frames: the memory
 * between the bottom of the stack and the stack pointer is unused while it is suspended.
 * Functions that start or stop an unwind or a rewind are not transformed, so gm_rt_switch
 * and gm_wasi_drive must not be inlined into other code, nor other code into them. */
__attribute__((import_module("asyncify"), import_name("start_unwind"))) void gm_asyncify_start_unwind(void *data);
__attribute__((import_module("asyncify"), import_name("stop_unwind"))) void gm_asyncify_stop_unwind(void);
__attribute__((import_module("asyncify"), import_name("start_rewind"))) void gm_asyncify_start_rewind(void *data);
__attribute__((import_module("asyncify"), import_name("stop_rewind"))) void gm_asyncify_stop_rewind(void);
/* The bounds of the module's own stack, from the linker. */
extern char __stack_low, __stack_high;

typedef struct {
    uintptr_t cur, end;   /* Asyncify's data: where its saved state goes; must come first */
    uintptr_t sp;         /* the shadow stack pointer while it is suspended or before it starts */
    uintptr_t low;        /* the bottom of its stack */
    gm_fiber *fb;         /* the fiber it runs (NULL: the program's entry) */
    int suspended;        /* unwound; it is continued by rewinding */
} gm_wasi_ctx;

static gm_wasi_ctx gm_wasi_main_ctx;
static gm_wasi_ctx *gm_wasi_running, *gm_wasi_next;
static void *gm_wasi_arg;
static int gm_wasi_rewinding;

__attribute__((noinline)) static uintptr_t gm_wasi_get_sp(void) {
    uintptr_t sp;
    __asm__ volatile("global.get __stack_pointer\n\tlocal.set %0" : "=r"(sp));
    return sp;
}

__attribute__((noinline)) static void gm_wasi_set_sp(uintptr_t sp) {
    __asm__ volatile("local.get %0\n\tglobal.set __stack_pointer" : : "r"(sp));
}

/* Called through pointers, so that the C compiler cannot inline them into gm_wasi_drive. */
static void (*volatile gm_wasi_fiber_entry)(gm_fiber *) = gm_fiber_entry;
static int (*volatile gm_wasi_entry)(gm_node *);

__attribute__((noinline)) static void *gm_rt_switch(void **save, void *to, void *arg) {
    if (gm_wasi_rewinding) {
        /* The rewind of the context that called this has arrived back here. */
        gm_wasi_rewinding = 0;
        gm_asyncify_stop_rewind();
        return gm_wasi_arg;
    }
    gm_wasi_ctx *me = gm_wasi_running;
    *save = me;
    me->sp = gm_wasi_get_sp();
    me->cur = (me->low + 15) & ~(uintptr_t)15;
    /* Room for Asyncify's state; it checks the end only when the unwind is over, so the
     * driver checks it with the real end itself (see gm_wasi_drive). */
    me->end = UINTPTR_MAX & ~(uintptr_t)15;
    me->suspended = 1;
    gm_wasi_next = (gm_wasi_ctx *)to;
    gm_wasi_arg = arg;
    gm_asyncify_start_unwind(me);
    return NULL;
}

__attribute__((noinline)) static int gm_wasi_drive(int (*f)(gm_node *), gm_node *cx) {
    uintptr_t base = gm_wasi_get_sp();
    gm_wasi_entry = f;
    gm_wasi_main_ctx.low = (uintptr_t)&__stack_low;
    gm_wasi_main_ctx.sp = base;
    gm_wasi_ctx *c = &gm_wasi_main_ctx;
    for (;;) {
        gm_wasi_running = c;
        gm_wasi_set_sp(c->sp);
        if (c->suspended) {
            c->suspended = 0;
            gm_wasi_rewinding = 1;
            gm_asyncify_start_rewind(c);
        }
        int status = 0;
        if (c->fb == NULL) status = gm_wasi_entry(cx);
        else gm_wasi_fiber_entry(c->fb);
        gm_wasi_set_sp(base);
        if (gm_wasi_next == NULL) {   /* the entry returned */
            gm_wasi_running = NULL;
            return status;
        }
        /* The saved state must have stayed below the frames it describes. */
        if (c->cur > c->sp) {
            gm_asyncify_stop_unwind();
            gm_stack_overflow();
        }
        gm_asyncify_stop_unwind();
        c = gm_wasi_next;
        gm_wasi_next = NULL;
    }
}

/* An export called while the program runs (from foreign code) is under the driver already. */
GM_API void gm_run_export_fibers(int (*f)(gm_node *)) {
    if (gm_wasi_running != NULL) (void)f(NULL);
    else (void)gm_wasi_drive(f, NULL);
}

/* A fiber's context sits at the top of its stack, and its frames start below it. */
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    gm_wasi_ctx *c = (gm_wasi_ctx *)((top - sizeof(gm_wasi_ctx)) & ~(uintptr_t)15);
    memset(c, 0, sizeof *c);
    c->low = top - len;
    c->sp = (uintptr_t)c;
    c->fb = fb;
    return c;
}
#elif defined(__x86_64__) && defined(_WIN32)
/* The Win64 convention: arguments in rcx, rdx, r8; callee-saved are rbx, rbp, rdi, rsi,
 * r12-r15 and xmm6-xmm15. A context also holds the stack bounds in the thread information
 * block (StackBase, StackLimit, DeallocationStack at gs:0x08, 0x10, 0x1478), which the
 * system consults when it dispatches an exception: they describe the running stack. The
 * saved context is 192 bytes (xmm6-15 at 0, the three bounds at 160) below the eight
 * saved registers and the return address. */
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
__asm__(
    ".text\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_switch") "\n"
    GM_SYM("gm_rt_switch") ":\n"
    "    pushq %rbp\n"
    "    pushq %rbx\n"
    "    pushq %rdi\n"
    "    pushq %rsi\n"
    "    pushq %r12\n"
    "    pushq %r13\n"
    "    pushq %r14\n"
    "    pushq %r15\n"
    "    subq $192, %rsp\n"
    "    movups %xmm6, 0(%rsp)\n"
    "    movups %xmm7, 16(%rsp)\n"
    "    movups %xmm8, 32(%rsp)\n"
    "    movups %xmm9, 48(%rsp)\n"
    "    movups %xmm10, 64(%rsp)\n"
    "    movups %xmm11, 80(%rsp)\n"
    "    movups %xmm12, 96(%rsp)\n"
    "    movups %xmm13, 112(%rsp)\n"
    "    movups %xmm14, 128(%rsp)\n"
    "    movups %xmm15, 144(%rsp)\n"
    "    movq %gs:0x08, %r10\n"
    "    movq %r10, 160(%rsp)\n"
    "    movq %gs:0x10, %r10\n"
    "    movq %r10, 168(%rsp)\n"
    "    movq %gs:0x1478, %r10\n"
    "    movq %r10, 176(%rsp)\n"
    "    movq %rsp, (%rcx)\n"
    "    movq %rdx, %rsp\n"
    "    movq 160(%rsp), %r10\n"
    "    movq %r10, %gs:0x08\n"
    "    movq 168(%rsp), %r10\n"
    "    movq %r10, %gs:0x10\n"
    "    movq 176(%rsp), %r10\n"
    "    movq %r10, %gs:0x1478\n"
    "    movups 0(%rsp), %xmm6\n"
    "    movups 16(%rsp), %xmm7\n"
    "    movups 32(%rsp), %xmm8\n"
    "    movups 48(%rsp), %xmm9\n"
    "    movups 64(%rsp), %xmm10\n"
    "    movups 80(%rsp), %xmm11\n"
    "    movups 96(%rsp), %xmm12\n"
    "    movups 112(%rsp), %xmm13\n"
    "    movups 128(%rsp), %xmm14\n"
    "    movups 144(%rsp), %xmm15\n"
    "    addq $192, %rsp\n"
    "    popq %r15\n"
    "    popq %r14\n"
    "    popq %r13\n"
    "    popq %r12\n"
    "    popq %rsi\n"
    "    popq %rdi\n"
    "    popq %rbx\n"
    "    popq %rbp\n"
    "    movq %r8, %rax\n"
    "    ret\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_fiber_tramp") "\n"
    GM_SYM("gm_rt_fiber_tramp") ":\n"
    "    movq %r12, %rcx\n"
    "    subq $32, %rsp\n"
    "    callq *%r13\n"
    "    ud2\n");

/* The initial context of a fiber whose stack ends at `top` (16-byte aligned) and spans
 * `len` bytes. After the switch "returns" into the trampoline, rsp is 16 bytes below top. */
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    void **sp = (void **)(top - 280);
    memset(sp, 0, 264);
    sp[20] = (void *)top;                 /* StackBase */
    sp[21] = (void *)(top - len);         /* StackLimit */
    sp[22] = (void *)(top - len);         /* DeallocationStack */
    sp[24 + 2] = (void *)gm_fiber_entry;  /* r13 */
    sp[24 + 3] = fb;                      /* r12 */
    sp[24 + 8] = (void *)gm_rt_fiber_tramp;
    return sp;
}
#elif defined(__x86_64__)
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
__asm__(
    ".text\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_switch") "\n"
    GM_SYM("gm_rt_switch") ":\n"
    "    pushq %rbp\n"
    "    pushq %rbx\n"
    "    pushq %r12\n"
    "    pushq %r13\n"
    "    pushq %r14\n"
    "    pushq %r15\n"
    "    movq %rsp, (%rdi)\n"
    "    movq %rsi, %rsp\n"
    "    popq %r15\n"
    "    popq %r14\n"
    "    popq %r13\n"
    "    popq %r12\n"
    "    popq %rbx\n"
    "    popq %rbp\n"
    "    movq %rdx, %rax\n"
    "    ret\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_fiber_tramp") "\n"
    GM_SYM("gm_rt_fiber_tramp") ":\n"
    "    movq %r12, %rdi\n"
    "    callq *%r13\n"
    "    ud2\n");

/* The initial context of a fiber whose stack ends at `top` (16-byte aligned). */
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    (void)len;
    void **sp = (void **)(top - 72);
    sp[0] = NULL;                       /* r15 */
    sp[1] = NULL;                       /* r14 */
    sp[2] = (void *)gm_fiber_entry;     /* r13 */
    sp[3] = fb;                         /* r12 */
    sp[4] = NULL;                       /* rbx */
    sp[5] = NULL;                       /* rbp */
    sp[6] = (void *)gm_rt_fiber_tramp;  /* return address */
    return sp;
}
#elif defined(__aarch64__) && defined(_WIN32)
/* AArch64 Windows: the AAPCS64 callee-saved registers as on other systems (x18 is the
 * platform register, which holds the thread information block and is left alone), and, as
 * on x86-64 Windows, the running stack's bounds in that block (StackBase, StackLimit,
 * DeallocationStack at x18 + 0x08, 0x10, 0x1478), which exception dispatch consults. The
 * saved context is 192 bytes: x19-x30 at 0, d8-d15 at 96, the three bounds at 160. */
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
__asm__(
    ".text\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_switch") "\n"
    GM_SYM("gm_rt_switch") ":\n"
    "    sub sp, sp, #192\n"
    "    stp x19, x20, [sp, #0]\n"
    "    stp x21, x22, [sp, #16]\n"
    "    stp x23, x24, [sp, #32]\n"
    "    stp x25, x26, [sp, #48]\n"
    "    stp x27, x28, [sp, #64]\n"
    "    stp x29, x30, [sp, #80]\n"
    "    stp d8, d9, [sp, #96]\n"
    "    stp d10, d11, [sp, #112]\n"
    "    stp d12, d13, [sp, #128]\n"
    "    stp d14, d15, [sp, #144]\n"
    "    ldr x9, [x18, #0x08]\n"
    "    ldr x10, [x18, #0x10]\n"
    "    ldr x11, [x18, #0x1478]\n"
    "    stp x9, x10, [sp, #160]\n"
    "    str x11, [sp, #176]\n"
    "    mov x9, sp\n"
    "    str x9, [x0]\n"
    "    mov sp, x1\n"
    "    ldp x9, x10, [sp, #160]\n"
    "    ldr x11, [sp, #176]\n"
    "    str x9, [x18, #0x08]\n"
    "    str x10, [x18, #0x10]\n"
    "    str x11, [x18, #0x1478]\n"
    "    ldp x19, x20, [sp, #0]\n"
    "    ldp x21, x22, [sp, #16]\n"
    "    ldp x23, x24, [sp, #32]\n"
    "    ldp x25, x26, [sp, #48]\n"
    "    ldp x27, x28, [sp, #64]\n"
    "    ldp x29, x30, [sp, #80]\n"
    "    ldp d8, d9, [sp, #96]\n"
    "    ldp d10, d11, [sp, #112]\n"
    "    ldp d12, d13, [sp, #128]\n"
    "    ldp d14, d15, [sp, #144]\n"
    "    add sp, sp, #192\n"
    "    mov x0, x2\n"
    "    ret\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_fiber_tramp") "\n"
    GM_SYM("gm_rt_fiber_tramp") ":\n"
    "    mov x0, x19\n"
    "    blr x20\n"
    "    brk #0\n");

static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    void **sp = (void **)(top - 192);
    memset(sp, 0, 192);
    sp[0] = fb;                         /* x19 */
    sp[1] = (void *)gm_fiber_entry;     /* x20 */
    sp[11] = (void *)gm_rt_fiber_tramp; /* x30 */
    sp[20] = (void *)top;               /* StackBase */
    sp[21] = (void *)(top - len);       /* StackLimit */
    sp[22] = (void *)(top - len);       /* DeallocationStack */
    return sp;
}
#elif defined(__aarch64__)
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
__asm__(
    ".text\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_switch") "\n"
    GM_SYM("gm_rt_switch") ":\n"
    "    sub sp, sp, #160\n"
    "    stp x19, x20, [sp, #0]\n"
    "    stp x21, x22, [sp, #16]\n"
    "    stp x23, x24, [sp, #32]\n"
    "    stp x25, x26, [sp, #48]\n"
    "    stp x27, x28, [sp, #64]\n"
    "    stp x29, x30, [sp, #80]\n"
    "    stp d8, d9, [sp, #96]\n"
    "    stp d10, d11, [sp, #112]\n"
    "    stp d12, d13, [sp, #128]\n"
    "    stp d14, d15, [sp, #144]\n"
    "    mov x9, sp\n"
    "    str x9, [x0]\n"
    "    mov sp, x1\n"
    "    ldp x19, x20, [sp, #0]\n"
    "    ldp x21, x22, [sp, #16]\n"
    "    ldp x23, x24, [sp, #32]\n"
    "    ldp x25, x26, [sp, #48]\n"
    "    ldp x27, x28, [sp, #64]\n"
    "    ldp x29, x30, [sp, #80]\n"
    "    ldp d8, d9, [sp, #96]\n"
    "    ldp d10, d11, [sp, #112]\n"
    "    ldp d12, d13, [sp, #128]\n"
    "    ldp d14, d15, [sp, #144]\n"
    "    add sp, sp, #160\n"
    "    mov x0, x2\n"
    "    ret\n"
    ".p2align 4\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_fiber_tramp") "\n"
    GM_SYM("gm_rt_fiber_tramp") ":\n"
    "    mov x0, x19\n"
    "    blr x20\n"
    "    brk #0\n");

static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    (void)len;
    void **sp = (void **)(top - 160);
    memset(sp, 0, 160);
    sp[0] = fb;                         /* x19 */
    sp[1] = (void *)gm_fiber_entry;     /* x20 */
    sp[11] = (void *)gm_rt_fiber_tramp; /* x30 */
    return sp;
}
#elif defined(__s390x__)
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
/* The saved context is 144 bytes: r6-r14 at 0, f8-f15 at 72. */
__asm__(
    ".text\n"
    ".align 8\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_switch") "\n"
    GM_SYM("gm_rt_switch") ":\n"
    "    aghi %r15, -144\n"
    "    stmg %r6, %r14, 0(%r15)\n"
    "    std %f8, 72(%r15)\n"
    "    std %f9, 80(%r15)\n"
    "    std %f10, 88(%r15)\n"
    "    std %f11, 96(%r15)\n"
    "    std %f12, 104(%r15)\n"
    "    std %f13, 112(%r15)\n"
    "    std %f14, 120(%r15)\n"
    "    std %f15, 128(%r15)\n"
    "    stg %r15, 0(%r2)\n"
    "    lgr %r15, %r3\n"
    "    lmg %r6, %r14, 0(%r15)\n"
    "    ld %f8, 72(%r15)\n"
    "    ld %f9, 80(%r15)\n"
    "    ld %f10, 88(%r15)\n"
    "    ld %f11, 96(%r15)\n"
    "    ld %f12, 104(%r15)\n"
    "    ld %f13, 112(%r15)\n"
    "    ld %f14, 120(%r15)\n"
    "    ld %f15, 128(%r15)\n"
    "    aghi %r15, 144\n"
    "    lgr %r2, %r4\n"
    "    br %r14\n"
    ".align 8\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_fiber_tramp") "\n"
    GM_SYM("gm_rt_fiber_tramp") ":\n"
    "    lgr %r2, %r6\n"
    "    basr %r14, %r7\n"
    "    .short 0\n");

/* The initial context of a fiber whose stack ends at `top`: the 144 saved bytes, and above
 * them the 160-byte register save area the entry function's frame sits on. */
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    (void)len;
    void **sp = (void **)(top - 144 - 160);
    memset(sp, 0, 144);
    sp[0] = fb;                         /* r6 */
    sp[1] = (void *)gm_fiber_entry;     /* r7 */
    sp[8] = (void *)gm_rt_fiber_tramp;  /* r14 */
    return sp;
}
#else
static void *gm_rt_switch(void **save, void *to, void *arg) {
    (void)save; (void)to; (void)arg;
    gm_trap("fibers are not supported on this architecture", NULL, 0, 0);
}
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    (void)top; (void)len; (void)fb;
    return NULL;
}
#endif

