/* The runtime of programs compiled by the Gamma C back end.
 *
 * This file is the single-translation-unit amalgamation of the runtime modules below.
 * The compiler expands `#include "rt_..."` relative to the runtime directory when emitting
 * C, and C compilers compiling `gm_rt.c` directly resolve them via the include path. */

#include "rt_core.c"
#include "rt_c_heap.c"
#include "rt_safe.c"
#include "rt_safe_heap.c"
#include "rt_float_table.c"
#include "rt_format.c"
#include "rt_sys.c"
#include "rt_sys_posix.c"
#include "rt_proc_posix.c"
#include "rt_sys_win.c"
#include "rt_proc_win.c"
#include "rt_heap.c"
#include "rt_hash.c"
#include "rt_threads.c"
#include "rt_ctx_switch.c"
#include "rt_fibers.c"
