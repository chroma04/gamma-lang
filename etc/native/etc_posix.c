/* Small portable wrappers over POSIX interfaces whose types differ between systems
 * (termios, winsize, sigaction), for etc/posix. Only the C library is used. */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE 1
#define _DARWIN_C_SOURCE 1
#include <errno.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/utsname.h>
#include <termios.h>
#include <unistd.h>

/* The size of the buffer etc_term_raw saves the old settings into. */
size_t etc_term_state_size(void) { return sizeof(struct termios); }

/* Puts the terminal on fd into raw mode, saving the old settings in saved (at least
 * etc_term_state_size() bytes). Returns 0, or errno. */
int etc_term_raw(int fd, void *saved) {
    struct termios t;
    if (tcgetattr(fd, &t) != 0) return errno;
    memcpy(saved, &t, sizeof t);
    t.c_iflag &= ~(tcflag_t)(BRKINT | ICRNL | INPCK | ISTRIP | IXON);
    t.c_oflag &= ~(tcflag_t)(OPOST);
    t.c_cflag |= (tcflag_t)(CS8);
    t.c_lflag &= ~(tcflag_t)(ECHO | ICANON | IEXTEN | ISIG);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    if (tcsetattr(fd, TCSAFLUSH, &t) != 0) return errno;
    return 0;
}

/* Restores settings saved by etc_term_raw. */
int etc_term_restore(int fd, const void *saved) {
    struct termios t;
    memcpy(&t, saved, sizeof t);
    return tcsetattr(fd, TCSAFLUSH, &t) == 0 ? 0 : errno;
}

/* Turns echo of typed characters on or off (for password prompts). */
int etc_term_echo(int fd, int on) {
    struct termios t;
    if (tcgetattr(fd, &t) != 0) return errno;
    if (on) t.c_lflag |= (tcflag_t)ECHO; else t.c_lflag &= ~(tcflag_t)ECHO;
    return tcsetattr(fd, TCSAFLUSH, &t) == 0 ? 0 : errno;
}

/* The terminal's size in characters; 0 on success, else errno. */
int etc_term_size(int fd, uint16_t *rows, uint16_t *cols) {
    struct winsize w;
    if (ioctl(fd, TIOCGWINSZ, &w) != 0) return errno;
    *rows = w.ws_row;
    *cols = w.ws_col;
    return 0;
}

int etc_isatty(int fd) { return isatty(fd); }

/* Signals: a handler that counts deliveries, read and reset with etc_signal_take. */
#define ETC_NSIG 65
static volatile sig_atomic_t etc_signal_counts[ETC_NSIG];

static void etc_signal_count(int sig) {
    if (sig > 0 && sig < ETC_NSIG) etc_signal_counts[sig]++;
}

/* how: 0 count, 1 default, 2 ignore. Returns 0 or errno. */
int etc_signal_set(int sig, int how) {
    if (sig <= 0 || sig >= ETC_NSIG) return EINVAL;
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sigemptyset(&sa.sa_mask);
    sa.sa_handler = how == 0 ? etc_signal_count : how == 1 ? SIG_DFL : SIG_IGN;
    sa.sa_flags = SA_RESTART;
    return sigaction(sig, &sa, NULL) == 0 ? 0 : errno;
}

/* How many times sig arrived since the last call. */
int etc_signal_take(int sig) {
    if (sig <= 0 || sig >= ETC_NSIG) return 0;
    int n = (int)etc_signal_counts[sig];
    etc_signal_counts[sig] = 0;
    return n;
}

int etc_raise(int sig) { return raise(sig) == 0 ? 0 : errno; }

/* uname fields, each NUL-terminated into its buffer of n bytes. */
int etc_uname(char *sys, char *node, char *rel, char *ver, char *mach, size_t n) {
    struct utsname u;
    if (uname(&u) != 0) return errno;
    if (n == 0) return EINVAL;
    strncpy(sys, u.sysname, n - 1); sys[n - 1] = 0;
    strncpy(node, u.nodename, n - 1); node[n - 1] = 0;
    strncpy(rel, u.release, n - 1); rel[n - 1] = 0;
    strncpy(ver, u.version, n - 1); ver[n - 1] = 0;
    strncpy(mach, u.machine, n - 1); mach[n - 1] = 0;
    return 0;
}

int etc_errno(void) { return errno; }
#endif
