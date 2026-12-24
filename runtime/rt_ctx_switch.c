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

#if defined(GM_WASI)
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
#elif defined(__arm__)
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
/* 32-bit Arm, in instructions that A32, Thumb-2 and Thumb-1 (Cortex-M0) all have. The saved
 * context is 40 bytes: r3 (padding), r8-r11, r4-r7 and lr. With floating-point registers
 * d8-d15 are above it, which the callee saves whichever way floats are passed. */
#ifdef __thumb__
#define GM_ARM_FUNC(name) ".thumb\n.p2align 2\n" GM_ASM_GLOBL name "\n.type " name ", %function\n.thumb_func\n" name ":\n"
#else
#define GM_ARM_FUNC(name) ".arm\n.p2align 2\n" GM_ASM_GLOBL name "\n.type " name ", %function\n" name ":\n"
#endif
#ifdef __ARM_FP
#define GM_ARM_FP_BYTES 64
#define GM_ARM_FP(i) "    " i " {d8-d15}\n"
#else
#define GM_ARM_FP_BYTES 0
#define GM_ARM_FP(i)
#endif
__asm__(
    ".syntax unified\n"
    ".text\n"
    GM_ARM_FUNC(GM_SYM("gm_rt_switch"))
    GM_ARM_FP("vpush")
    "    push {r4-r7, lr}\n"
    "    mov r4, r8\n"
    "    mov r5, r9\n"
    "    mov r6, r10\n"
    "    mov r7, r11\n"
    "    push {r3-r7}\n"
    "    mov r3, sp\n"
    "    str r3, [r0]\n"
    "    mov sp, r1\n"
    "    pop {r3-r7}\n"
    "    mov r8, r4\n"
    "    mov r9, r5\n"
    "    mov r10, r6\n"
    "    mov r11, r7\n"
    "    pop {r4-r7}\n"
    "    pop {r3}\n"
    "    mov lr, r3\n"
    GM_ARM_FP("vpop")
    "    mov r0, r2\n"
    "    bx lr\n"
    GM_ARM_FUNC(GM_SYM("gm_rt_fiber_tramp"))
    "    mov r0, r4\n"
    "    blx r5\n"
    "    udf #0\n");

/* The initial context of a fiber whose stack ends at `top`. */
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    (void)len;
    void **sp = (void **)(top - 40 - GM_ARM_FP_BYTES);
    memset(sp, 0, 40 + GM_ARM_FP_BYTES);
    sp[5] = fb;                         /* r4 */
    sp[6] = (void *)gm_fiber_entry;     /* r5 */
    sp[9] = (void *)gm_rt_fiber_tramp;  /* lr */
    return sp;
}
#elif defined(__riscv) && !defined(__riscv_32e) && !defined(__riscv_64e)
extern void *gm_rt_switch(void **save, void *to, void *arg) __asm__(GM_SYM("gm_rt_switch"));
extern void gm_rt_fiber_tramp(void) __asm__(GM_SYM("gm_rt_fiber_tramp"));
/* RISC-V, 32-bit and 64-bit: ra and s0-s11 in the first 16 words of the saved context, and
 * above them fs0-fs11 as wide as the calling convention passes them. (Under the
 * soft-float conventions no floating-point register keeps its value over a call.) */
#if __riscv_xlen == 64
#define GM_RV_L "ld"
#define GM_RV_S "sd"
#define GM_RV_X(i) "8*" #i
#define GM_RV_WORDS 128
#else
#define GM_RV_L "lw"
#define GM_RV_S "sw"
#define GM_RV_X(i) "4*" #i
#define GM_RV_WORDS 64
#endif
#if defined(__riscv_float_abi_double)
#define GM_RV_FP_BYTES 96
#define GM_RV_FP(op, i) "    f" op "d fs" #i ", " GM_RV_STR(GM_RV_WORDS) "+8*" #i "(sp)\n"
#elif defined(__riscv_float_abi_single)
#define GM_RV_FP_BYTES 48
#define GM_RV_FP(op, i) "    f" op "w fs" #i ", " GM_RV_STR(GM_RV_WORDS) "+4*" #i "(sp)\n"
#else
#define GM_RV_FP_BYTES 0
#define GM_RV_FP(op, i)
#endif
#define GM_RV_STR_(x) #x
#define GM_RV_STR(x) GM_RV_STR_(x)
#define GM_RV_ALL(x, f) \
    "    " x " ra, " GM_RV_X(0) "(sp)\n" \
    "    " x " s0, " GM_RV_X(1) "(sp)\n" \
    "    " x " s1, " GM_RV_X(2) "(sp)\n" \
    "    " x " s2, " GM_RV_X(3) "(sp)\n" \
    "    " x " s3, " GM_RV_X(4) "(sp)\n" \
    "    " x " s4, " GM_RV_X(5) "(sp)\n" \
    "    " x " s5, " GM_RV_X(6) "(sp)\n" \
    "    " x " s6, " GM_RV_X(7) "(sp)\n" \
    "    " x " s7, " GM_RV_X(8) "(sp)\n" \
    "    " x " s8, " GM_RV_X(9) "(sp)\n" \
    "    " x " s9, " GM_RV_X(10) "(sp)\n" \
    "    " x " s10, " GM_RV_X(11) "(sp)\n" \
    "    " x " s11, " GM_RV_X(12) "(sp)\n" \
    GM_RV_FP(f, 0) GM_RV_FP(f, 1) GM_RV_FP(f, 2) GM_RV_FP(f, 3) GM_RV_FP(f, 4) GM_RV_FP(f, 5) \
    GM_RV_FP(f, 6) GM_RV_FP(f, 7) GM_RV_FP(f, 8) GM_RV_FP(f, 9) GM_RV_FP(f, 10) GM_RV_FP(f, 11)
#define GM_RV_BYTES (GM_RV_WORDS + GM_RV_FP_BYTES)
__asm__(
    ".text\n"
    ".p2align 2\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_switch") "\n"
    GM_SYM("gm_rt_switch") ":\n"
    "    addi sp, sp, -(" GM_RV_STR(GM_RV_WORDS) "+" GM_RV_STR(GM_RV_FP_BYTES) ")\n"
    GM_RV_ALL(GM_RV_S, "s")
    "    " GM_RV_S " sp, 0(a0)\n"
    "    mv sp, a1\n"
    GM_RV_ALL(GM_RV_L, "l")
    "    addi sp, sp, " GM_RV_STR(GM_RV_WORDS) "+" GM_RV_STR(GM_RV_FP_BYTES) "\n"
    "    mv a0, a2\n"
    "    ret\n"
    ".p2align 2\n"
    GM_ASM_GLOBL GM_SYM("gm_rt_fiber_tramp") "\n"
    GM_SYM("gm_rt_fiber_tramp") ":\n"
    "    mv a0, s0\n"
    "    jalr s1\n"
    "    ebreak\n");

/* The initial context of a fiber whose stack ends at `top` (16-byte aligned). */
static void *gm_ctx_init(uintptr_t top, size_t len, gm_fiber *fb) {
    (void)len;
    void **sp = (void **)(top - GM_RV_BYTES);
    memset(sp, 0, GM_RV_BYTES);
    sp[0] = (void *)gm_rt_fiber_tramp;  /* ra */
    sp[1] = fb;                         /* s0 */
    sp[2] = (void *)gm_fiber_entry;     /* s1 */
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

