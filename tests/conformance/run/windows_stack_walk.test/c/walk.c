/* The number of frames on the stack, from the unwind information of their functions; negative if
 * a function that moves the stack pointer has none, which ends the walk early. */
#include <windows.h>

#ifdef __aarch64__
#define PC Pc
#else
#define PC Rip
#endif

int walk_depth(void) {
    CONTEXT c;
    int n = 0;
    RtlCaptureContext(&c);
    while (c.PC != 0 && n < 1000) {
        DWORD64 base, establisher;
        void *data;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.PC, &base, NULL);
        if (f == NULL) return -1000 - n;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.PC, f, &c, &data, &establisher, NULL);
        n++;
    }
    return n;
}
