/* Gamma runtime: POSIX and WASI child processes (Proc). */

#if !defined(GM_FREESTANDING) && !defined(_WIN32)
#ifdef GM_WASI
/* WASI offers no processes to start: every operation of the Proc effect fails with
 * IoError.Unsupported. */
GM_API int64_t gm_proc_launch(const void *argv, size_t argc, const void *env, size_t envc, const void *dir,
                              size_t dir_len, const void *program, size_t program_len, uint32_t flags) {
    (void)argv; (void)argc; (void)env; (void)envc; (void)dir; (void)dir_len; (void)program; (void)program_len;
    (void)flags;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_proc_write_in(int64_t h, const void *data, size_t n) {
    (void)h; (void)data; (void)n;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_proc_close_in(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_proc_read_out(int64_t h, void *buf, size_t n) { (void)h; (void)buf; (void)n; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_proc_wait(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_proc_try_wait(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_proc_kill(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_proc_fork(void) { return gm_io_error(ENOTSUP); }
GM_API void gm_proc_fork_exit(int32_t status) { exit(status); }
#else
/* ---- child processes (the Proc effect) -------------------------------------------------
 *
 * A handle names the child in a table (see gm_table). Our ends of the pipes are
 * close-on-exec, so no child inherits another's. */

typedef struct {
    pid_t pid;
    int group;                   /* the child leads a process group of its own, which kill ends */
    int in_fd, out_fd, err_fd;   /* our ends of the pipes; -1 when there is none or it is closed */
    int reaped;                  /* the process has been waited for (guarded by gm_rt_lock) */
    int waiting;                 /* a wait is in progress (guarded by gm_rt_lock) */
    int refs;                    /* the table's reference and the calls in progress (guarded by gm_rt_lock) */
} gm_proc;

static gm_table gm_procs;

/* Held from creating a child's pipes until our copies of its ends are closed, so that
 * gm_proc_fork's child inherits no other child's pipe ends. */
static pthread_mutex_t gm_spawn_lock = PTHREAD_MUTEX_INITIALIZER;

/* A pipe whose both ends are close-on-exec. */
static int gm_pipe_cloexec(int fds[2]) {
#if defined(__linux__)
    return pipe2(fds, O_CLOEXEC);
#else
    if (pipe(fds) != 0) return -1;
    fcntl(fds[0], F_SETFD, FD_CLOEXEC);
    fcntl(fds[1], F_SETFD, FD_CLOEXEC);
    return 0;
#endif
}

/* Moves *fd to a descriptor above 2 (so that the child's dup2 calls cannot clobber it). */
static int gm_fd_above_std(int *fd) {
    if (*fd > 2) return 0;
    int n = fcntl(*fd, F_DUPFD_CLOEXEC, 3);
    if (n < 0) return -1;
    close(*fd);
    *fd = n;
    return 0;
}

/* A NUL-terminated copy of n bytes, or NULL if they contain a NUL. */
static char *gm_cstr(const void *p, size_t n) {
    if (n > 0 && memchr(p, 0, n) != NULL) return NULL;
    char *s = (char *)malloc(n + 1);
    if (s == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (n > 0) memcpy(s, p, n);
    s[n] = 0;
    return s;
}

/* The file that the program named in `name` stands for, as execvp finds it: a name with a
 * slash is used as it is; any other is searched for in the directories of PATH (an empty
 * entry is the current directory) and must be an executable file. Returns a new string, or
 * NULL with *err set. */
static char *gm_find_program(const char *name, int *err) {
    if (strchr(name, '/') != NULL) return strdup(name);
    if (name[0] == 0) {
        *err = ENOENT;
        return NULL;
    }
    const char *path = getenv("PATH");
    if (path == NULL) path = "/usr/bin:/bin";
    size_t nl = strlen(name);
    int denied = 0;
    for (const char *p = path;;) {
        const char *end = strchr(p, ':');
        size_t dl = end ? (size_t)(end - p) : strlen(p);
        char *file = (char *)malloc(dl + nl + 3);
        if (file == NULL) gm_trap("out of memory", NULL, 0, 0);
        if (dl == 0) {
            memcpy(file, ".", 1);
            dl = 1;
        } else {
            memcpy(file, p, dl);
        }
        file[dl] = '/';
        memcpy(file + dl + 1, name, nl + 1);
        struct stat st;
        if (stat(file, &st) == 0 && S_ISREG(st.st_mode)) {
            if (access(file, X_OK) == 0) return file;
            denied = 1;
        }
        free(file);
        if (end == NULL) break;
        p = end + 1;
    }
    *err = denied ? EACCES : ENOENT;
    return NULL;
}

static void gm_free_cstrs(char **v, size_t n) {
    if (v == NULL) return;
    for (size_t i = 0; i < n; i++) free(v[i]);
    free(v);
}

/* Copies n strings into a NULL-terminated array; NULL if one contains a NUL. */
static char **gm_cstr_array(const gm_rt_str *v, size_t n) {
    char **out = (char **)calloc(n + 1, sizeof(char *));
    if (out == NULL) gm_trap("out of memory", NULL, 0, 0);
    for (size_t i = 0; i < n; i++) {
        out[i] = gm_cstr(v[i].ptr, v[i].len);
        if (out[i] == NULL) {
            gm_free_cstrs(out, i);
            return NULL;
        }
    }
    return out;
}

extern char **environ;

/* Frees a NULL-terminated array of strings. */
static void gm_free_cstr_list(char **v) {
    if (v == NULL) return;
    for (size_t i = 0; v[i] != NULL; i++) free(v[i]);
    free(v);
}

/* The environment of a child: ours, or an empty one if `clear`, with the n entries applied in
 * order: "NAME=value" sets NAME, a bare "NAME" removes it. NULL if an entry is empty, has an
 * empty name or contains a NUL. */
static char **gm_child_env(const gm_rt_str *v, size_t n, int clear) {
    size_t base = 0;
    if (!clear)
        while (environ[base] != NULL) base++;
    char **out = (char **)calloc(base + n + 1, sizeof(char *));
    if (out == NULL) gm_trap("out of memory", NULL, 0, 0);
    size_t k = 0;
    for (size_t i = 0; i < base; i++) {
        out[k] = strdup(environ[i]);
        if (out[k] == NULL) gm_trap("out of memory", NULL, 0, 0);
        k++;
    }
    for (size_t i = 0; i < n; i++) {
        char *e = v[i].len == 0 ? NULL : gm_cstr(v[i].ptr, v[i].len);
        char *eq = e == NULL ? NULL : strchr(e, '=');
        size_t name = e == NULL ? 0 : eq != NULL ? (size_t)(eq - e) : strlen(e);
        if (name == 0) {
            free(e);
            gm_free_cstr_list(out);
            return NULL;
        }
        size_t j = 0;
        for (size_t m = 0; m < k; m++) {
            if (strncmp(out[m], e, name) == 0 && out[m][name] == '=') free(out[m]);
            else out[j++] = out[m];
        }
        k = j;
        if (eq != NULL) out[k++] = e;
        else free(e);
        out[k] = NULL;
    }
    out[k] = NULL;
    return out;
}

#ifdef GM_POSIX_SPAWN
/* Starts `prog` as the fork path of gm_proc_launch does: the streams of child_fd (where >= 0)
 * as its standard streams, SIGPIPE at its default action, no signal blocked, the directory
 * cwd unless empty, and its own process group if asked. Returns 0 or the errno of the
 * failure, a failed exec or chdir included. */
static int gm_posix_spawn(pid_t *pid, const char *prog, char **av, char **ev, const int *child_fd, const char *cwd,
                          uint32_t flags) {
    posix_spawn_file_actions_t fa;
    posix_spawnattr_t at;
    int err = posix_spawn_file_actions_init(&fa);
    if (err != 0) return err;
    err = posix_spawnattr_init(&at);
    if (err != 0) {
        posix_spawn_file_actions_destroy(&fa);
        return err;
    }
    for (int i = 0; i < 3 && err == 0; i++)
        if (child_fd[i] >= 0) err = posix_spawn_file_actions_adddup2(&fa, child_fd[i], i);
    if (err == 0 && cwd[0] != 0) err = posix_spawn_file_actions_addchdir_np(&fa, cwd);
    sigset_t none, pipe;
    sigemptyset(&none);
    sigemptyset(&pipe);
    sigaddset(&pipe, SIGPIPE);
    short how = POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
    if (flags & GM_PROC_GROUP) how |= POSIX_SPAWN_SETPGROUP;
    if (err == 0) err = posix_spawnattr_setflags(&at, how);
    if (err == 0) err = posix_spawnattr_setsigmask(&at, &none);
    if (err == 0) err = posix_spawnattr_setsigdefault(&at, &pipe);
    if (err == 0 && (flags & GM_PROC_GROUP)) err = posix_spawnattr_setpgroup(&at, 0);
    if (err == 0) err = posix_spawn(pid, prog, &fa, &at, av, ev);
    /* posix_spawn returns once the child has execed, its group made, where the clone it
     * makes (CLONE_VFORK) suspends the parent until then; qemu-user does not, so the
     * parent makes the group too. Whichever call comes second fails harmlessly: the group
     * is already there, or the child has execed with it. */
    if (err == 0 && (flags & GM_PROC_GROUP)) (void)setpgid(*pid, *pid);
    posix_spawnattr_destroy(&at);
    posix_spawn_file_actions_destroy(&fa);
    return err;
}
#endif

GM_API int64_t gm_proc_launch(const void *argv, size_t argc, const void *env, size_t envc, const void *dir,
                              size_t dir_len, const void *program, size_t program_len, uint32_t flags) {
    if (argc == 0) return gm_io_error(EINVAL);
    char **av = gm_cstr_array((const gm_rt_str *)argv, argc);
    int own_env = (flags & GM_PROC_CLEAR_ENV) || envc > 0;
    char **ev = own_env ? gm_child_env((const gm_rt_str *)env, envc, flags & GM_PROC_CLEAR_ENV) : NULL;
    char *cwd = gm_cstr(dir, dir_len);
    int err = 0;
    char *prog = NULL;
    if (av == NULL || (own_env && ev == NULL) || cwd == NULL) {
        err = EINVAL;
    } else {
        char *name = (flags & GM_PROC_PROGRAM) ? gm_cstr(program, program_len) : NULL;
        if ((flags & GM_PROC_PROGRAM) && name == NULL) err = EINVAL;
        else prog = gm_find_program(name != NULL ? name : av[0], &err);
        free(name);
    }
    if (prog == NULL) {
        gm_free_cstrs(av, argc);
        gm_free_cstr_list(ev);
        free(cwd);
        return gm_io_error(err);
    }
    /* What we have printed comes before anything the child prints. */
    gm_flush();
    fflush(stderr);

    /* Per stream: the child's end, and ours. */
    int child_fd[3] = {-1, -1, -1}, mine[3] = {-1, -1, -1};
    int null_fd = -1;
    pthread_mutex_lock(&gm_spawn_lock);
    for (int i = 0; i < 3 && err == 0; i++) {
        int mode = (int)((flags >> (2 * i)) & 3);
        if (mode == 1) {
            if (null_fd < 0) {
                null_fd = open("/dev/null", O_RDWR | O_CLOEXEC);
                if (null_fd < 0 || gm_fd_above_std(&null_fd) != 0) err = errno;
            }
            child_fd[i] = null_fd;
        } else if (mode == 2) {
            int p[2];
            if (gm_pipe_cloexec(p) != 0) {
                err = errno;
                break;
            }
            int c = i == 0 ? p[0] : p[1], m = i == 0 ? p[1] : p[0];
            if (gm_fd_above_std(&c) != 0 || gm_fd_above_std(&m) != 0) {
                err = errno;
                close(c);
                close(m);
                break;
            }
            child_fd[i] = c;
            mine[i] = m;
#if defined(F_SETNOSIGPIPE)
            if (i == 0) fcntl(m, F_SETNOSIGPIPE, 1);
#endif
        }
    }
    pid_t pid = -1;
#ifdef GM_POSIX_SPAWN
    if (err == 0) err = gm_posix_spawn(&pid, prog, av, own_env ? ev : environ, child_fd, cwd, flags);
#else
    int errp[2] = {-1, -1};
    if (err == 0 && gm_pipe_cloexec(errp) != 0) err = errno;
    if (err == 0) {
        sigset_t all, old;
        sigfillset(&all);
        pthread_sigmask(SIG_SETMASK, &all, &old);
        pid = fork();
        if (pid == 0) {
            /* The child: only async-signal-safe calls. */
            if ((flags & GM_PROC_GROUP) && setpgid(0, 0) != 0) goto child_fail;
            for (int i = 0; i < 3; i++)
                if (child_fd[i] >= 0 && dup2(child_fd[i], i) < 0) goto child_fail;
            signal(SIGPIPE, SIG_DFL);
            sigset_t none;
            sigemptyset(&none);
            pthread_sigmask(SIG_SETMASK, &none, NULL);
            if (cwd[0] != 0 && chdir(cwd) != 0) goto child_fail;
            execve(prog, av, own_env ? ev : environ);
        child_fail:;
            int e = errno;
            ssize_t w = write(errp[1], &e, sizeof e);
            (void)w;
            _exit(127);
        }
        pthread_sigmask(SIG_SETMASK, &old, NULL);
        /* The child makes its group before it execs, and we wait below for the exec, so the
         * group exists when spawn returns. Calling setpgid here as well would race with the
         * child's call, which some systems then fail with EPERM. */
        if (pid < 0) err = errno;
    }
    if (errp[1] >= 0) close(errp[1]);
    if (err == 0) {
        /* A failed exec (or chdir) reports its errno through the pipe, which closes on exec. */
        int e = 0;
        ssize_t r;
        do r = read(errp[0], &e, sizeof e); while (r < 0 && errno == EINTR);
        if (r == (ssize_t)sizeof e) {
            err = e;
            int st;
            while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {}
        }
    }
    if (errp[0] >= 0) close(errp[0]);
#endif
    for (int i = 0; i < 3; i++)
        if (child_fd[i] >= 0 && child_fd[i] != null_fd) close(child_fd[i]);
    if (null_fd >= 0) close(null_fd);
    pthread_mutex_unlock(&gm_spawn_lock);
    gm_free_cstrs(av, argc);
    gm_free_cstr_list(ev);
    free(cwd);
    free(prog);
    if (err != 0) {
        for (int i = 0; i < 3; i++)
            if (mine[i] >= 0) close(mine[i]);
        return gm_io_error(err);
    }
    gm_proc *p = (gm_proc *)calloc(1, sizeof(gm_proc));
    if (p == NULL) gm_trap("out of memory", NULL, 0, 0);
    p->pid = pid;
    p->group = (flags & GM_PROC_GROUP) != 0;
    p->in_fd = mine[0];
    p->out_fd = mine[1];
    p->err_fd = mine[2];
    p->refs = 1;
    int64_t h = gm_table_add(&gm_procs, p);
    if (h == 0) gm_trap("out of memory", NULL, 0, 0);
    return h;
}

/* Forks this process (Linux with glibc, which resets the stdio locks in the copy), to run
 * work in a copy of it whose state is already built. The child's
 * standard input is the null device and its output streams are pipes to us; it leads a
 * process group of its own. Returns 0 in the child, a handle as gm_proc_launch does in the
 * parent, or an IoError. Holding the runtime's lock and the standard streams across the fork
 * leaves the child no lock held by a thread it does not have and none of our buffered
 * output; holding gm_spawn_lock keeps it from inheriting the pipe ends of a child that
 * another thread is starting. The child ends with gm_proc_fork_exit. */
#if defined(__linux__) && defined(__GLIBC__)
GM_API int64_t gm_proc_fork(void) {
    gm_flush();
    fflush(stderr);
    pthread_mutex_lock(&gm_spawn_lock);
    int out[2] = {-1, -1}, err[2] = {-1, -1};
    int e = 0;
    int null_fd = open("/dev/null", O_RDWR | O_CLOEXEC);
    if (null_fd < 0 || gm_fd_above_std(&null_fd) != 0) e = errno;
    if (e == 0 && (gm_pipe_cloexec(out) != 0 || gm_fd_above_std(&out[0]) != 0 || gm_fd_above_std(&out[1]) != 0)) e = errno;
    if (e == 0 && (gm_pipe_cloexec(err) != 0 || gm_fd_above_std(&err[0]) != 0 || gm_fd_above_std(&err[1]) != 0)) e = errno;
    pid_t pid = -1;
    if (e == 0) {
        sigset_t all, old;
        sigfillset(&all);
        pthread_sigmask(SIG_SETMASK, &all, &old);
        flockfile(stdout);
        flockfile(stderr);
        gm_rt_acquire();
        pid = fork();
        if (pid < 0) e = errno;
#ifdef GM_SAFE_THREADS
        if (pid == 0) gm_safe_after_fork();
#endif
        gm_rt_release();
        funlockfile(stderr);
        funlockfile(stdout);
        if (pid == 0) {
            setpgid(0, 0);
            if (dup2(null_fd, 0) < 0 || dup2(out[1], 1) < 0 || dup2(err[1], 2) < 0) _exit(127);
            close(null_fd);
            close(out[0]);
            close(out[1]);
            close(err[0]);
            close(err[1]);
            pthread_mutex_unlock(&gm_spawn_lock);
            pthread_sigmask(SIG_SETMASK, &old, NULL);
            return 0;
        }
        /* Both sides make the group, so that it exists whichever runs first; with no exec in
         * between, the parent's call cannot come too late. */
        if (pid > 0) setpgid(pid, pid);
        pthread_sigmask(SIG_SETMASK, &old, NULL);
    }
    if (null_fd >= 0) close(null_fd);
    if (out[1] >= 0) close(out[1]);
    if (err[1] >= 0) close(err[1]);
    pthread_mutex_unlock(&gm_spawn_lock);
    if (e != 0) {
        if (out[0] >= 0) close(out[0]);
        if (err[0] >= 0) close(err[0]);
        return gm_io_error(e);
    }
    gm_proc *p = (gm_proc *)calloc(1, sizeof(gm_proc));
    if (p == NULL) gm_trap("out of memory", NULL, 0, 0);
    p->pid = pid;
    p->group = 1;
    p->in_fd = -1;
    p->out_fd = out[0];
    p->err_fd = err[0];
    p->refs = 1;
    int64_t h = gm_table_add(&gm_procs, p);
    if (h == 0) gm_trap("out of memory", NULL, 0, 0);
    return h;
}

/* Ends the child of gm_proc_fork with `status` once what it buffered is written, without
 * running the exit handlers of the process it is a copy of. */
GM_API void gm_proc_fork_exit(int32_t status) { _exit(gm_finish_main(status)); }
#else
/* Elsewhere a forked copy of a threaded process may find the standard streams and our locks
 * held by a thread it does not have (macOS: a mutex records its owner's thread id, which the
 * copy's thread does not share), so callers start a process instead. */
GM_API int64_t gm_proc_fork(void) { return gm_io_error(ENOTSUP); }
GM_API void gm_proc_fork_exit(int32_t status) { _exit(gm_finish_main(status)); }
#endif

/* The child of handle h, with a reference that gm_proc_put drops; NULL if h is not live. */
static gm_proc *gm_proc_get(int64_t h) {
    gm_rt_acquire();
    gm_proc *p = (gm_proc *)gm_table_get(&gm_procs, h);
    if (p != NULL) p->refs++;
    gm_rt_release();
    return p;
}

static void gm_proc_put(gm_proc *p) {
    gm_rt_acquire();
    int last = --p->refs == 0;
    gm_rt_release();
    if (last) free(p);
}

static int64_t gm_proc_write(gm_proc *p, const void *data, size_t n);
static int64_t gm_proc_read(gm_proc *p, void *buf, size_t n);

GM_API int64_t gm_proc_write_in(int64_t h, const void *data, size_t n) {
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    int64_t r = gm_proc_write(p, data, n);
    gm_proc_put(p);
    return r;
}

static int64_t gm_proc_write(gm_proc *p, const void *data, size_t n) {
    if (p->in_fd < 0) return gm_io_error(EINVAL);
    if (n > ((size_t)1 << 30)) n = (size_t)1 << 30;
#if defined(F_SETNOSIGPIPE)
    for (;;) {
        ssize_t r = write(p->in_fd, data, n);
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
#else
    /* Block SIGPIPE for this thread while writing; a signal that the write raised is
     * taken off again, so a closed pipe is only an error. If the reader goes away once part
     * of the data is in the pipe, the write raises the signal and returns that part. */
    sigset_t block, old, pending;
    sigemptyset(&block);
    sigaddset(&block, SIGPIPE);
    pthread_sigmask(SIG_BLOCK, &block, &old);
    sigpending(&pending);
    int was_pending = sigismember(&pending, SIGPIPE);
    ssize_t r;
    do r = write(p->in_fd, data, n); while (r < 0 && errno == EINTR);
    int e = errno;
    if (!was_pending && (r < 0 ? e == EPIPE : (size_t)r < n)) {
        struct timespec zero = {0, 0};
        while (sigtimedwait(&block, NULL, &zero) < 0 && errno == EINTR) {}
    }
    pthread_sigmask(SIG_SETMASK, &old, NULL);
    return r >= 0 ? (int64_t)r : gm_io_error(e);
#endif
}

GM_API int64_t gm_proc_close_in(int64_t h) {
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    if (p->in_fd >= 0) {
        close(p->in_fd);
        p->in_fd = -1;
    }
    gm_proc_put(p);
    return 0;
}

GM_API int64_t gm_proc_read_out(int64_t h, void *buf, size_t n) {
    gm_flush();
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    int64_t r = gm_proc_read(p, buf, n);
    gm_proc_put(p);
    return r;
}

static int64_t gm_proc_read(gm_proc *p, void *buf, size_t n) {
    if (n > 0xffffffffu) n = 0xffffffffu;
    if (n > ((size_t)1 << 30)) n = (size_t)1 << 30;
    for (;;) {
        struct pollfd f[2];
        int stream[2], nf = 0;
        if (p->out_fd >= 0) {
            f[nf] = (struct pollfd){.fd = p->out_fd, .events = POLLIN};
            stream[nf++] = 0;
        }
        if (p->err_fd >= 0) {
            f[nf] = (struct pollfd){.fd = p->err_fd, .events = POLLIN};
            stream[nf++] = 1;
        }
        if (nf == 0) return 0;
        if (n == 0) return gm_io_error(EINVAL);
        if (poll(f, (nfds_t)nf, -1) < 0) {
            if (errno == EINTR) continue;
            return gm_io_error(errno);
        }
        for (int k = 0; k < nf; k++) {
            if (f[k].revents == 0) continue;
            int *fd = stream[k] == 0 ? &p->out_fd : &p->err_fd;
            ssize_t r = read(*fd, buf, n);
            if (r < 0 && errno == EINTR) break;
            if (r < 0) return gm_io_error(errno);
            if (r == 0) {
                close(*fd);
                *fd = -1;
                break;
            }
            return (int64_t)r + ((int64_t)stream[k] << 32);
        }
    }
}

/* gm_proc_wait; with nohang, 2^33 if the child still runs (it is then not released). */
static int64_t gm_proc_wait_for(int64_t h, int nohang) {
    gm_flush();
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    gm_rt_acquire();
    int busy = p->waiting;
    p->waiting = 1;
    gm_rt_release();
    if (busy) {
        gm_proc_put(p);
        return gm_io_error(EBADF);
    }
    if (nohang) {
        siginfo_t ps;
        ps.si_pid = 0;
        while (waitid(P_PID, (id_t)p->pid, &ps, WEXITED | WNOHANG | WNOWAIT) != 0) {
            if (errno != EINTR) {
                int e = errno;
                gm_rt_acquire();
                p->waiting = 0;
                gm_rt_release();
                gm_proc_put(p);
                return gm_io_error(e);
            }
        }
        if (ps.si_pid == 0) {
            gm_rt_acquire();
            p->waiting = 0;
            gm_rt_release();
            gm_proc_put(p);
            return (int64_t)1 << 33;
        }
    }
    if (p->in_fd >= 0) close(p->in_fd);
    if (p->out_fd >= 0) close(p->out_fd);
    if (p->err_fd >= 0) close(p->err_fd);
    p->in_fd = p->out_fd = p->err_fd = -1;
    /* Wait without reaping, so that no kill can reach a recycled process id. */
    siginfo_t si;
    while (waitid(P_PID, (id_t)p->pid, &si, WEXITED | WNOWAIT) != 0) {
        if (errno != EINTR) {
            int e = errno;
            gm_rt_acquire();
            p->waiting = 0;
            gm_rt_release();
            gm_proc_put(p);
            return gm_io_error(e);
        }
    }
    int st = 0;
    gm_rt_acquire();
    while (waitpid(p->pid, &st, 0) < 0 && errno == EINTR) {}
    p->reaped = 1;
    gm_table_take(&gm_procs, h);
    p->refs -= 1;   /* the table's reference; ours is dropped below */
    gm_rt_release();
    gm_proc_put(p);
    if (WIFSIGNALED(st)) return (int64_t)WTERMSIG(st) + ((int64_t)1 << 32);
    return (int64_t)WEXITSTATUS(st);
}

GM_API int64_t gm_proc_wait(int64_t h) { return gm_proc_wait_for(h, 0); }
GM_API int64_t gm_proc_try_wait(int64_t h) { return gm_proc_wait_for(h, 1); }

GM_API int64_t gm_proc_kill(int64_t h) {
    gm_rt_acquire();
    gm_proc *p = (gm_proc *)gm_table_get(&gm_procs, h);
    int64_t r = p == NULL || p->reaped ? gm_io_error(EBADF) : (kill(p->group ? -p->pid : p->pid, SIGKILL) != 0 ? gm_io_error(errno) : 0);
    gm_rt_release();
    return r;
}
#endif /* GM_WASI */
#endif /* !GM_FREESTANDING && !_WIN32 */
