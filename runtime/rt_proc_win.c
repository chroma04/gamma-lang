/* Gamma runtime: Windows child processes (Proc) and command-line quoting. */

#ifndef GM_FREESTANDING
/* The command line that starts a Windows process from `argc` arguments, as UTF-8 in a new
 * NUL-terminated buffer of *len bytes: the arguments joined by spaces, each quoted by the
 * rules of the Microsoft C runtime (which splits it again): an argument that is empty or has a
 * space, tab, newline, vertical tab or quote is enclosed in quotes; a quote is preceded by a
 * backslash, and the backslashes before a quote (or before the closing quote) are doubled.
 * Defined on every system so that it can be tested everywhere. */
static char *gm_win_cmdline(const gm_rt_str *argv, size_t argc, size_t *len) {
    size_t cap = 1;
    for (size_t i = 0; i < argc; i++) cap += 2 * argv[i].len + 3;
    char *out = (char *)malloc(cap);
    if (out == NULL) gm_trap("out of memory", NULL, 0, 0);
    size_t n = 0;
    for (size_t i = 0; i < argc; i++) {
        const uint8_t *a = argv[i].ptr;
        size_t al = argv[i].len;
        if (i > 0) out[n++] = ' ';
        int quote = al == 0;
        for (size_t k = 0; k < al; k++)
            if (a[k] == ' ' || a[k] == '\t' || a[k] == '\n' || a[k] == '\v' || a[k] == '"') quote = 1;
        if (!quote) {
            if (al > 0) memcpy(out + n, a, al);
            n += al;
            continue;
        }
        out[n++] = '"';
        for (size_t k = 0; k < al;) {
            size_t bs = 0;
            while (k < al && a[k] == '\\') bs++, k++;
            if (k == al) {
                for (size_t j = 0; j < 2 * bs; j++) out[n++] = '\\';
            } else if (a[k] == '"') {
                for (size_t j = 0; j < 2 * bs + 1; j++) out[n++] = '\\';
                out[n++] = '"';
                k++;
            } else {
                for (size_t j = 0; j < bs; j++) out[n++] = '\\';
                out[n++] = (char)a[k++];
            }
        }
        out[n++] = '"';
    }
    out[n] = 0;
    *len = n;
    return out;
}

#ifdef _WIN32
/* ---- child processes (the Proc effect) -------------------------------------------------
 *
 * A handle names the child in a table (see gm_table). The pipes are anonymous pipes;
 * only the child's ends are inheritable, and starting a child is serialized, so no child
 * gets another's. */

typedef struct {
    HANDLE process;
    HANDLE job;                  /* the job object of a group, which kill ends; NULL if none */
    HANDLE in_h, out_h, err_h;   /* our ends of the pipes; NULL when there is none or it is closed */
    int reaped;                  /* guarded by gm_rt_lock */
    int waiting;                 /* a wait is in progress (guarded by gm_rt_lock) */
    int refs;                    /* the table's reference and the calls in progress (guarded by gm_rt_lock) */
} gm_proc;

static gm_table gm_procs;

static int gm_env_cmp(const void *a, const void *b) {
    return _wcsicmp(*(const wchar_t *const *)a, *(const wchar_t *const *)b);
}

static int gm_file_exists(const wchar_t *path) {
    DWORD a = GetFileAttributesW(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

/* The file `base` + one of the executable extensions in PATHEXT (those CreateProcess can
 * run), or `base` itself if it has an extension and exists. A new string, or NULL. */
static wchar_t *gm_with_extension(const wchar_t *base) {
    size_t bl = wcslen(base);
    const wchar_t *dot = wcsrchr(base, L'.'), *sep = NULL;
    for (const wchar_t *q = base; (q = wcspbrk(q, L"\\/")) != NULL; sep = q++) {}
    if (dot != NULL && (sep == NULL || dot > sep) && gm_file_exists(base)) return _wcsdup(base);
    wchar_t exts[1024];
    DWORD n = GetEnvironmentVariableW(L"PATHEXT", exts, 1024);
    if (n == 0 || n >= 1024) wcscpy(exts, L".COM;.EXE;.BAT;.CMD");
    wchar_t *file = (wchar_t *)malloc((bl + 1024 + 1) * sizeof(wchar_t));
    if (file == NULL) gm_trap("out of memory", NULL, 0, 0);
    for (wchar_t *e = exts; *e != 0;) {
        wchar_t *end = wcschr(e, L';');
        size_t el = end ? (size_t)(end - e) : wcslen(e);
        if ((el == 4 && (_wcsnicmp(e, L".com", 4) == 0 || _wcsnicmp(e, L".exe", 4) == 0 || _wcsnicmp(e, L".bat", 4) == 0 ||
                         _wcsnicmp(e, L".cmd", 4) == 0))) {
            memcpy(file, base, bl * sizeof(wchar_t));
            memcpy(file + bl, e, el * sizeof(wchar_t));
            file[bl + el] = 0;
            if (gm_file_exists(file)) return file;
        }
        if (end == NULL) break;
        e = end + 1;
    }
    free(file);
    return NULL;
}

/* The file that the program named in `name` stands for, found the way gm_find_program does
 * on other systems: a name with a directory part is used as it is; any other is searched for
 * in the directories of PATH, and never in the current directory or the directory of this
 * program (which CreateProcess would search first). Returns a new string, or NULL. */
static wchar_t *gm_find_program(const wchar_t *name) {
    if (name[0] == 0) return NULL;
    if (wcspbrk(name, L":\\/") != NULL) return gm_with_extension(name);
    DWORD pn = GetEnvironmentVariableW(L"PATH", NULL, 0);
    if (pn == 0) return NULL;
    wchar_t *path = (wchar_t *)malloc(((size_t)pn + 1) * sizeof(wchar_t));
    if (path == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (GetEnvironmentVariableW(L"PATH", path, pn + 1) == 0) {
        free(path);
        return NULL;
    }
    size_t nl = wcslen(name);
    wchar_t *found = NULL;
    for (wchar_t *d = path; found == NULL && *d != 0;) {
        wchar_t *end = wcschr(d, L';');
        size_t dl = end ? (size_t)(end - d) : wcslen(d);
        wchar_t *next = end ? end + 1 : d + dl;
        if (dl >= 2 && d[0] == L'"' && d[dl - 1] == L'"') d++, dl -= 2;
        if (dl > 0) {
            wchar_t *base = (wchar_t *)malloc((dl + nl + 2) * sizeof(wchar_t));
            if (base == NULL) gm_trap("out of memory", NULL, 0, 0);
            memcpy(base, d, dl * sizeof(wchar_t));
            size_t k = dl;
            if (d[dl - 1] != L'\\' && d[dl - 1] != L'/') base[k++] = L'\\';
            memcpy(base + k, name, (nl + 1) * sizeof(wchar_t));
            found = gm_with_extension(base);
            free(base);
        }
        d = next;
    }
    free(path);
    return found;
}

/* True if `prog` is a batch file, which Windows runs through cmd.exe. */
static int gm_is_batch(const wchar_t *prog) {
    size_t n = wcslen(prog);
    return n >= 4 && (_wcsicmp(prog + n - 4, L".bat") == 0 || _wcsicmp(prog + n - 4, L".cmd") == 0);
}

/* True if the argument holds a character that cmd.exe treats specially whatever the quoting
 * of the command line, so that it cannot be passed to a batch file safely. */
static int gm_cmd_unsafe(const gm_rt_str *a) {
    for (size_t i = 0; i < a->len; i++)
        if (strchr("\"%!^&|<>\r\n", a->ptr[i]) != NULL) return 1;
    return 0;
}

/* A child's end of a pipe is inheritable; ours is not. */
static int gm_make_pipe(HANDLE *child_end, HANDLE *our_end, int child_reads) {
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    HANDLE r, w;
    if (!CreatePipe(&r, &w, &sa, 0)) return -1;
    *child_end = child_reads ? r : w;
    *our_end = child_reads ? w : r;
    SetHandleInformation(*our_end, HANDLE_FLAG_INHERIT, 0);
    return 0;
}

GM_API int64_t gm_proc_launch(const void *argv, size_t argc, const void *env, size_t envc, const void *dir,
                              size_t dir_len, const void *program, size_t program_len, uint32_t flags) {
    if (argc == 0) return gm_io_error(EINVAL);
    const gm_rt_str *av = (const gm_rt_str *)argv, *ev = (const gm_rt_str *)env;
    size_t clen;
    char *cmd8 = gm_win_cmdline(av, argc, &clen);
    wchar_t *cmd = cmd8 ? gm_wide(cmd8, clen) : NULL;
    free(cmd8);
    wchar_t *cwd = dir_len ? gm_wide(dir, dir_len) : NULL;
    wchar_t **entries = NULL;
    wchar_t *block = NULL;
    int bad = cmd == NULL || (dir_len && cwd == NULL);
    size_t nentries = 0;
    if (((flags & GM_PROC_CLEAR_ENV) || envc > 0) && !bad) {
        /* Ours (unless cleared), then each change: "NAME=value" sets, "NAME" removes. Names
         * compare without case; a name may start with '=' (the drive entries). */
        size_t base = 0;
        wchar_t *mine_env = (flags & GM_PROC_CLEAR_ENV) ? NULL : GetEnvironmentStringsW();
        for (wchar_t *e = mine_env; e != NULL && *e != 0; e += wcslen(e) + 1) base++;
        entries = (wchar_t **)calloc(base + envc + 1, sizeof(wchar_t *));
        if (entries == NULL) gm_trap("out of memory", NULL, 0, 0);
        for (wchar_t *e = mine_env; e != NULL && *e != 0; e += wcslen(e) + 1) {
            entries[nentries] = _wcsdup(e);
            if (entries[nentries] == NULL) gm_trap("out of memory", NULL, 0, 0);
            nentries++;
        }
        if (mine_env != NULL) FreeEnvironmentStringsW(mine_env);
        for (size_t i = 0; i < envc && !bad; i++) {
            wchar_t *e = ev[i].len == 0 ? NULL : gm_wide(ev[i].ptr, ev[i].len);
            wchar_t *eq = e == NULL ? NULL : wcschr(e, L'=');
            size_t name = e == NULL ? 0 : eq != NULL ? (size_t)(eq - e) : wcslen(e);
            if (name == 0) {
                free(e);
                bad = 1;
                break;
            }
            size_t j = 0;
            for (size_t m = 0; m < nentries; m++) {
                wchar_t *q = wcschr(entries[m][0] ? entries[m] + 1 : entries[m], L'=');
                size_t len = q != NULL ? (size_t)(q - entries[m]) : wcslen(entries[m]);
                if (len == name && _wcsnicmp(entries[m], e, name) == 0) free(entries[m]);
                else entries[j++] = entries[m];
            }
            nentries = j;
            if (eq != NULL) entries[nentries++] = e;
            else free(e);
        }
        if (!bad) {
            size_t total = 1;
            for (size_t i = 0; i < nentries; i++) total += wcslen(entries[i]) + 1;
            qsort(entries, nentries, sizeof(wchar_t *), gm_env_cmp);
            block = (wchar_t *)calloc(total + 1, sizeof(wchar_t));
            if (block == NULL) gm_trap("out of memory", NULL, 0, 0);
            wchar_t *q = block;
            for (size_t i = 0; i < nentries; i++) {
                size_t l = wcslen(entries[i]) + 1;
                memcpy(q, entries[i], l * sizeof(wchar_t));
                q += l;
            }
        }
    }
    int64_t result = 0;
    wchar_t *prog = NULL;
    if (!bad) {
        const gm_rt_str *pn = (flags & GM_PROC_PROGRAM) ? NULL : &av[0];
        wchar_t *name = pn ? gm_wide(pn->ptr, pn->len) : gm_wide(program, program_len);
        prog = name ? gm_find_program(name) : NULL;
        free(name);
        if (prog == NULL) {
            result = gm_io_error(ENOENT);
        } else if (gm_is_batch(prog)) {
            for (size_t i = 0; i < argc && result == 0; i++)
                if (gm_cmd_unsafe(&av[i])) result = gm_io_error(EINVAL);
        }
    }
    HANDLE child_h[3] = {NULL, NULL, NULL}, mine[3] = {NULL, NULL, NULL};
    HANDLE null_h = INVALID_HANDLE_VALUE;
    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof pi);
    HANDLE job = NULL;
    if (bad) {
        result = gm_io_error(EINVAL);
    } else if (result == 0) {
        gm_flush();
        fflush(stderr);
        gm_rt_acquire();   /* only one child's pipes are inheritable at a time */
        for (int i = 0; i < 3 && result == 0; i++) {
            int mode = (int)((flags >> (2 * i)) & 3);
            if (mode == 0) {
                child_h[i] = GetStdHandle(i == 0 ? STD_INPUT_HANDLE : i == 1 ? STD_OUTPUT_HANDLE : STD_ERROR_HANDLE);
                if (child_h[i] != NULL && child_h[i] != INVALID_HANDLE_VALUE)
                    SetHandleInformation(child_h[i], HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
            } else if (mode == 1) {
                if (null_h == INVALID_HANDLE_VALUE) {
                    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
                    null_h = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                         &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
                    if (null_h == INVALID_HANDLE_VALUE) result = gm_win_err(GetLastError());
                }
                child_h[i] = null_h;
            } else if (gm_make_pipe(&child_h[i], &mine[i], i == 0) != 0) {
                result = gm_win_err(GetLastError());
            }
        }
        if (result == 0) {
            STARTUPINFOW si;
            memset(&si, 0, sizeof si);
            si.cb = sizeof si;
            si.dwFlags = STARTF_USESTDHANDLES;
            si.hStdInput = child_h[0];
            si.hStdOutput = child_h[1];
            si.hStdError = child_h[2];
            /* A group is a job object; the child starts suspended until it belongs to it. */
            DWORD how = CREATE_UNICODE_ENVIRONMENT | ((flags & GM_PROC_GROUP) ? CREATE_SUSPENDED : 0);
            if (!CreateProcessW(prog, cmd, NULL, NULL, TRUE, how, block, cwd, &si, &pi)) {
                result = gm_win_err(GetLastError());
            } else if (flags & GM_PROC_GROUP) {
                job = CreateJobObjectW(NULL, NULL);
                if (job == NULL || !AssignProcessToJobObject(job, pi.hProcess)) {
                    result = gm_win_err(GetLastError());
                    TerminateProcess(pi.hProcess, 1);
                    WaitForSingleObject(pi.hProcess, INFINITE);
                    CloseHandle(pi.hProcess);
                    CloseHandle(pi.hThread);
                    if (job != NULL) CloseHandle(job);
                    job = NULL;
                } else {
                    ResumeThread(pi.hThread);
                }
            }
        }
        for (int i = 0; i < 3; i++)
            if (mine[i] != NULL && child_h[i] != NULL && child_h[i] != null_h) CloseHandle(child_h[i]);
        if (null_h != INVALID_HANDLE_VALUE) CloseHandle(null_h);
        gm_rt_release();
    }
    if (entries != NULL) {
        for (size_t i = 0; i < nentries; i++) free(entries[i]);
        free(entries);
    }
    free(block);
    free(cmd);
    free(cwd);
    free(prog);
    if (result != 0) {
        for (int i = 0; i < 3; i++)
            if (mine[i] != NULL) CloseHandle(mine[i]);
        return result;
    }
    CloseHandle(pi.hThread);
    gm_proc *p = (gm_proc *)calloc(1, sizeof(gm_proc));
    if (p == NULL) gm_trap("out of memory", NULL, 0, 0);
    p->process = pi.hProcess;
    p->job = job;
    p->in_h = mine[0];
    p->out_h = mine[1];
    p->err_h = mine[2];
    p->refs = 1;
    int64_t h = gm_table_add(&gm_procs, p);
    if (h == 0) gm_trap("out of memory", NULL, 0, 0);
    return h;
}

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
    if (!last) return;
    CloseHandle(p->process);
    if (p->job != NULL) CloseHandle(p->job);
    free(p);
}

/* The error code of a failed pipe operation: a pipe whose other end is closed. */
static int64_t gm_pipe_err(DWORD e) {
    if (e == ERROR_NO_DATA || e == ERROR_BROKEN_PIPE) return gm_io_error(EPIPE);
    return gm_win_err(e);
}

GM_API int64_t gm_proc_write_in(int64_t h, const void *data, size_t n) {
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    int64_t r;
    DWORD wrote = 0;
    if (p->in_h == NULL) r = gm_io_error(EINVAL);
    else if (!WriteFile(p->in_h, data, (DWORD)(n < GM_CHUNK ? n : GM_CHUNK), &wrote, NULL)) r = gm_pipe_err(GetLastError());
    else r = (int64_t)wrote;
    gm_proc_put(p);
    return r;
}

GM_API int64_t gm_proc_close_in(int64_t h) {
    gm_proc *p = gm_proc_get(h);
    if (p == NULL) return gm_io_error(EBADF);
    if (p->in_h != NULL) {
        CloseHandle(p->in_h);
        p->in_h = NULL;
    }
    gm_proc_put(p);
    return 0;
}

/* True if the pipe has data, or its writer has gone (a read then reports the end). */
static int gm_pipe_ready(HANDLE h) {
    DWORD avail = 0;
    return !PeekNamedPipe(h, NULL, 0, NULL, &avail, NULL) || avail > 0;
}

static int64_t gm_proc_read(gm_proc *p, void *buf, size_t n);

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
    if (n > GM_CHUNK) n = GM_CHUNK;
    for (;;) {
        if (p->out_h == NULL && p->err_h == NULL) return 0;
        if (n == 0) return gm_io_error(EINVAL);
        HANDLE *hs[2] = {&p->out_h, &p->err_h};
        int took = 0;
        for (int k = 0; k < 2; k++) {
            if (*hs[k] == NULL || !gm_pipe_ready(*hs[k])) continue;
            DWORD got = 0;
            if (!ReadFile(*hs[k], buf, (DWORD)n, &got, NULL)) {
                DWORD e = GetLastError();
                if (e != ERROR_BROKEN_PIPE) return gm_pipe_err(e);
                got = 0;
            }
            if (got == 0) {
                CloseHandle(*hs[k]);
                *hs[k] = NULL;
                took = 1;
                break;
            }
            return (int64_t)got + ((int64_t)k << 32);
        }
        if (!took) Sleep(1);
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
    if (nohang && WaitForSingleObject(p->process, 0) == WAIT_TIMEOUT) {
        gm_rt_acquire();
        p->waiting = 0;
        gm_rt_release();
        gm_proc_put(p);
        return (int64_t)1 << 33;
    }
    if (p->in_h != NULL) CloseHandle(p->in_h);
    if (p->out_h != NULL) CloseHandle(p->out_h);
    if (p->err_h != NULL) CloseHandle(p->err_h);
    p->in_h = p->out_h = p->err_h = NULL;
    if (WaitForSingleObject(p->process, INFINITE) != WAIT_OBJECT_0) {
        int64_t e = gm_win_err(GetLastError());
        gm_rt_acquire();
        p->waiting = 0;
        gm_rt_release();
        gm_proc_put(p);
        return e;
    }
    DWORD code = 0;
    GetExitCodeProcess(p->process, &code);
    gm_rt_acquire();
    p->reaped = 1;
    gm_table_take(&gm_procs, h);
    p->refs -= 1;   /* the table's reference; ours is dropped below */
    gm_rt_release();
    gm_proc_put(p);
    return (int64_t)code;
}

GM_API int64_t gm_proc_wait(int64_t h) { return gm_proc_wait_for(h, 0); }
GM_API int64_t gm_proc_try_wait(int64_t h) { return gm_proc_wait_for(h, 1); }

GM_API int64_t gm_proc_kill(int64_t h) {
    gm_rt_acquire();
    gm_proc *p = (gm_proc *)gm_table_get(&gm_procs, h);
    int64_t r = 0;
    if (p == NULL || p->reaped) {
        r = gm_io_error(EBADF);
    } else if (p->job != NULL ? !TerminateJobObject(p->job, 1) : !TerminateProcess(p->process, 1)) {
        /* Access is denied once the process has ended; killing it then is not an error. */
        DWORD e = GetLastError();
        if (WaitForSingleObject(p->process, 0) != WAIT_OBJECT_0) r = gm_win_err(e);
    }
    gm_rt_release();
    return r;
}

/* Windows has no fork: callers start a process instead. */
GM_API int64_t gm_proc_fork(void) { return gm_io_error(ENOTSUP); }
GM_API void gm_proc_fork_exit(int32_t status) { exit(status); }
#endif /* _WIN32 */
#endif /* GM_FREESTANDING */
