/* Startup code and hardware for running tests/freestanding/firmware.gm on emulated machines
 * without an operating system (QEMU): the Arm MPS2-AN386 board (a Cortex-M4) and the RISC-V
 * `virt` board. The firmware's output goes to the machine's console, and the program ends the
 * emulator with its exit status. With CRASH defined it runs the trap test of harness.c, and
 * with MACHINE defined tests/freestanding/machine.gm, for which it has a timer interrupt. */
#include <stddef.h>
#include <stdint.h>

extern void gm_entry(void);
extern unsigned char gm_crash(size_t i);

/* The memory functions a freestanding object may need, written so that the compiler cannot turn
 * them into calls of themselves (this file is compiled with -fno-builtin). */
void *memcpy(void *dst, const void *src, size_t n) {
    unsigned char *d = dst;
    const unsigned char *s = src;
    while (n--) *d++ = *s++;
    return dst;
}
void *memmove(void *dst, const void *src, size_t n) {
    unsigned char *d = dst;
    const unsigned char *s = src;
    if (d < s) {
        while (n--) *d++ = *s++;
    } else {
        while (n--) d[n] = s[n];
    }
    return dst;
}
void *memset(void *dst, int c, size_t n) {
    unsigned char *d = dst;
    while (n--) *d++ = (unsigned char)c;
    return dst;
}
int memcmp(const void *a, const void *b, size_t n) {
    const unsigned char *x = a, *y = b;
    for (; n; n--, x++, y++) {
        if (*x != *y) return *x - *y;
    }
    return 0;
}

#if defined(__arm__)
/* The names that clang calls them by on Arm (which the C libraries of its toolchains have). */
void __aeabi_memcpy(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memcpy4(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memcpy8(void *d, const void *s, size_t n) { memcpy(d, s, n); }
void __aeabi_memmove(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memmove4(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memmove8(void *d, const void *s, size_t n) { memmove(d, s, n); }
void __aeabi_memset(void *d, size_t n, int c) { memset(d, c, n); }
void __aeabi_memset4(void *d, size_t n, int c) { memset(d, c, n); }
void __aeabi_memset8(void *d, size_t n, int c) { memset(d, c, n); }
void __aeabi_memclr(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr4(void *d, size_t n) { memset(d, 0, n); }
void __aeabi_memclr8(void *d, size_t n) { memset(d, 0, n); }

/* Arm semihosting: QEMU (with -semihosting) writes characters to its standard output and
 * exits with a status. */
static uintptr_t semihost(uintptr_t op, void *arg) {
    register uintptr_t r0 __asm__("r0") = op;
    register void *r1 __asm__("r1") = arg;
    __asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
    return r0;
}
void uart_putc(unsigned char c) { (void)semihost(0x03 /* SYS_WRITEC */, &c); }
static _Noreturn void stop(int status) {
    uint32_t args[2] = {0x20026 /* ADP_Stopped_ApplicationExit */, (uint32_t)status};
    (void)semihost(0x20 /* SYS_EXIT_EXTENDED */, args);
    for (;;) {}
}
#elif defined(__riscv)
/* The `virt` board's 16550 serial port and its test device, which ends the emulator. */
void uart_putc(unsigned char c) { *(volatile uint8_t *)0x10000000 = c; }
static _Noreturn void stop(int status) {
    *(volatile uint32_t *)0x100000 = status == 0 ? 0x5555 : ((uint32_t)status << 16) | 0x3333;
    for (;;) {}
}
#else
#error "no machine for this architecture"
#endif

static void puts_n(const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) uart_putc((unsigned char)s[i]);
}
static void puts_z(const char *s) {
    while (*s) uart_putc((unsigned char)*s++);
}
static void put_uint(uint32_t v) {
    char b[10];
    size_t n = 0;
    do {
        b[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n) uart_putc((unsigned char)b[--n]);
}

void harness_trap(const unsigned char *msg, size_t len, unsigned line, unsigned col, size_t file_len) {
    puts_z("TRAP: ");
    puts_n((const char *)msg, len);
    puts_z(" (line ");
    put_uint(line);
    puts_z(", col ");
    put_uint(col);
    puts_z(", file name of ");
    put_uint((uint32_t)file_len);
    puts_z(" bytes)\n");
    stop(3);
}

#ifdef MACHINE
extern void gm_machine(void);
extern void gm_tick(void);
static volatile uint32_t tick_count;
uint32_t ticks(void) { return tick_count; }
void put(int32_t x) {
    if (x < 0) uart_putc('-');
    put_uint(x < 0 ? 0u - (uint32_t)x : (uint32_t)x);
    uart_putc('\n');
}
/* The program was compiled without knowing about interrupts, so a handler may be entered
 * anywhere in it. */
#if defined(__arm__)
#define SYSTICK ((volatile uint32_t *)0xe000e010)
static void on_timer(void) {
    gm_tick();
    tick_count++;
}
void timer_start(void) {
    SYSTICK[1] = 997;
    SYSTICK[2] = 0;
    SYSTICK[0] = 7;
}
uint32_t timer_stop(void) {
    SYSTICK[0] = 0;
    __asm__ volatile("dsb\n\tisb");
    return tick_count;
}
#else
#define MTIMECMP ((volatile uint32_t *)0x02004000)
#define MTIME ((volatile uint32_t *)0x0200bff8)
static void timer_next(void) {
    uint64_t at = (((uint64_t)MTIME[1] << 32) | MTIME[0]) + 203;
    MTIMECMP[1] = 0xffffffff;
    MTIMECMP[0] = (uint32_t)at;
    MTIMECMP[1] = (uint32_t)(at >> 32);
}
__attribute__((interrupt("machine"), aligned(4))) static void on_timer(void) {
    gm_tick();
    tick_count++;
    timer_next();
}
void timer_start(void) {
    timer_next();
    __asm__ volatile("csrw mtvec, %0\n\tcsrs mie, %1\n\tcsrsi mstatus, 8" : : "r"(on_timer), "r"(0x80));
}
uint32_t timer_stop(void) {
    __asm__ volatile("csrci mstatus, 8\n\tcsrw mie, zero");
    return tick_count;
}
#endif
#endif

extern unsigned char __bss_start[], __bss_end[];

_Noreturn void gm_bare_main(void) {
    for (unsigned char *p = __bss_start; p < __bss_end; p++) *p = 0;
#if defined(MACHINE)
    gm_machine();
#elif defined(CRASH)
    puts_z("in range: ");
    put_uint(gm_crash(2));
    puts_z("\nout of range: ");
    put_uint(gm_crash(9));
    puts_z("\nnot reached\n");
#else
    gm_entry();
#endif
    stop(0);
}

#if defined(__arm__)
/* Turns the floating-point registers on, if the program uses them, before any code that does. */
__attribute__((naked, noreturn)) void gm_bare_reset(void) {
    __asm__ volatile(
#ifdef __ARM_FP
        "ldr r0, =0xe000ed88\n\tldr r1, [r0]\n\torr r1, r1, #0xf00000\n\tstr r1, [r0]\n\tdsb\n\tisb\n\t"
#endif
        "ldr r0, =gm_bare_main\n\tbx r0\n\t.ltorg");
}
/* The vector table: the initial stack pointer, the reset handler and, last, the timer's. */
extern uint32_t __stack_top[];
__attribute__((section(".vectors"), used)) static const void *const vectors[16] = {
    __stack_top, (const void *)gm_bare_reset,
#ifdef MACHINE
    [15] = (const void *)on_timer,
#endif
};
#else
__asm__(".section .text.start\n"
        ".global _start\n"
        "_start:\n"
        "    la sp, __stack_top\n"
        "    li t0, 0x2000\n"
        "    csrs mstatus, t0\n"      /* the floating-point registers, if there are any */
        "    call gm_bare_main\n");
#endif
