/* Gamma runtime: Windows system services (In, Clock, Rand, Fs, Net). */

#if !defined(GM_FREESTANDING) && defined(_WIN32)
/* Windows: the system services on the Win32 API and Winsock 2. Paths and names cross the
 * boundary as UTF-8 and are converted to UTF-16 for the wide-character calls. Files are
 * C runtime descriptors (so a handle is an int, as elsewhere) opened in binary mode;
 * sockets are SOCKET values. */

/* The error code (see gm_io_error) of the Win32 error `e`. The kinds the interpreter
 * distinguishes map to the same codes as there; any other error is Other(e). */
static int64_t gm_win_err(DWORD e) {
    switch (e) {
    case ERROR_FILE_NOT_FOUND: case ERROR_PATH_NOT_FOUND: case ERROR_INVALID_DRIVE:
    case ERROR_BAD_NETPATH: case ERROR_BAD_NET_NAME:
        return gm_io_error(ENOENT);
    case ERROR_ACCESS_DENIED: return gm_io_error(EACCES);
    case ERROR_ALREADY_EXISTS: case ERROR_FILE_EXISTS: return gm_io_error(EEXIST);
    case ERROR_INVALID_PARAMETER: return gm_io_error(EINVAL);
    case ERROR_DISK_FULL: case ERROR_HANDLE_DISK_FULL: return gm_io_error(ENOSPC);
    case ERROR_BROKEN_PIPE: return gm_io_error(EPIPE);
    case ERROR_SEM_TIMEOUT: case WAIT_TIMEOUT: return gm_io_error(ETIMEDOUT);
    default: return -1000 - (int64_t)e;
    }
}

/* The error code of the Winsock error `e`. */
static int64_t gm_wsa_err(int e) {
    switch (e) {
    case WSAEINTR: return gm_io_error(EINTR);
    case WSAEWOULDBLOCK: return gm_io_error(EAGAIN);
    case WSAEACCES: return gm_io_error(EACCES);
    case WSAEINVAL: return gm_io_error(EINVAL);
    case WSAECONNRESET: case WSAECONNABORTED: return gm_io_error(ECONNRESET);
    case WSAECONNREFUSED: return gm_io_error(ECONNREFUSED);
    case WSAETIMEDOUT: return gm_io_error(ETIMEDOUT);
    case WSAESHUTDOWN: return gm_io_error(EPIPE);
    default: return -1000 - (int64_t)e;
    }
}

/* A NUL-terminated UTF-16 copy of the UTF-8 text at p (freed by the caller), or NULL if it
 * contains a NUL or is not valid UTF-8. */
static wchar_t *gm_wide(const void *p, size_t n) {
    if ((n > 0 && memchr(p, 0, n) != NULL) || n > 0x7fffffff) return NULL;
    int wn = n ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)p, (int)n, NULL, 0) : 0;
    if (n && wn == 0) return NULL;
    wchar_t *w = (wchar_t *)malloc(((size_t)wn + 1) * sizeof(wchar_t));
    if (w == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (wn) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, (const char *)p, (int)n, w, wn);
    w[wn] = 0;
    return w;
}

/* The UTF-8 form of the UTF-16 text w (wn units) in a new NUL-terminated buffer; *len is its length. */
static char *gm_utf8(const wchar_t *w, int wn, size_t *len) {
    int n = wn ? WideCharToMultiByte(CP_UTF8, 0, w, wn, NULL, 0, NULL, NULL) : 0;
    char *s = (char *)malloc((size_t)n + 1);
    if (s == NULL) gm_trap("out of memory", NULL, 0, 0);
    if (n) WideCharToMultiByte(CP_UTF8, 0, w, wn, s, n, NULL, NULL);
    s[n] = 0;
    if (len) *len = (size_t)n;
    return s;
}

#define GM_CHUNK ((size_t)1 << 30)

GM_API int64_t gm_sys_read(void *p, size_t n) {
    gm_flush();
    for (;;) {
        int r = _read(0, p, (unsigned)(n < GM_CHUNK ? n : GM_CHUNK));
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
}

GM_API uint64_t gm_clock_now(void) {
    static LARGE_INTEGER freq;
    LARGE_INTEGER c;
    if (freq.QuadPart == 0) QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&c);
    uint64_t f = (uint64_t)freq.QuadPart, v = (uint64_t)c.QuadPart;
    return (v / f) * 1000000000u + (v % f) * 1000000000u / f;
}

GM_API int64_t gm_clock_wall(void) {
    FILETIME ft;
    GetSystemTimePreciseAsFileTime(&ft);
    uint64_t t = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;   /* 100 ns since 1601 */
    return ((int64_t)t - 116444736000000000LL) * 100;
}

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x2
#endif

GM_API void gm_clock_sleep(uint64_t ns) {
    gm_flush();
    HANDLE t = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (t != NULL) {
        LARGE_INTEGER due;
        due.QuadPart = -(int64_t)((ns + 99) / 100);
        if (due.QuadPart < 0 && SetWaitableTimer(t, &due, 0, NULL, NULL, FALSE)) {
            WaitForSingleObject(t, INFINITE);
            CloseHandle(t);
            return;
        }
        CloseHandle(t);
    }
    uint64_t ms = (ns + 999999) / 1000000;
    while (ms > 0) {
        DWORD step = ms > 0x7fffffffu ? 0x7fffffffu : (DWORD)ms;
        Sleep(step);
        ms -= step;
    }
}

GM_API void gm_rand_fill(void *vp, size_t n) {
    uint8_t *p = (uint8_t *)vp;
    while (n > 0) {
        ULONG k = n > 0x10000000u ? 0x10000000u : (ULONG)n;
        if (BCryptGenRandom(NULL, p, k, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
            gm_trap("cannot read random bytes", NULL, 0, 0);
        p += k;
        n -= k;
    }
}

/* Opens a file as a C runtime descriptor. All sharing is allowed, including deletion of an
 * open file, as for the interpreter. */
GM_API int64_t gm_fs_open(const void *path, size_t len, uint32_t flags) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    bool rd = (flags & GM_FS_READ) || !(flags & (GM_FS_WRITE | GM_FS_APPEND));
    bool wr = (flags & GM_FS_WRITE) != 0, ap = (flags & GM_FS_APPEND) != 0;
    DWORD access = (rd ? GENERIC_READ : 0) | (wr ? GENERIC_WRITE : 0) | (ap && !wr ? FILE_APPEND_DATA : 0);
    DWORD disp = OPEN_EXISTING;
    if (flags & GM_FS_EXCLUSIVE) disp = CREATE_NEW;
    else if ((flags & GM_FS_CREATE) && (flags & GM_FS_TRUNCATE)) disp = CREATE_ALWAYS;
    else if (flags & GM_FS_CREATE) disp = OPEN_ALWAYS;
    else if (flags & GM_FS_TRUNCATE) disp = TRUNCATE_EXISTING;
    HANDLE h = CreateFileW(w, access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, disp,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD err = GetLastError();
    free(w);
    if (h == INVALID_HANDLE_VALUE) return gm_win_err(err);
    int fd = _open_osfhandle((intptr_t)h, _O_BINARY | (ap ? _O_APPEND : 0) | (rd && !wr && !ap ? _O_RDONLY : 0));
    if (fd < 0) {
        CloseHandle(h);
        return gm_io_error(EMFILE);
    }
    return (int64_t)fd;
}

GM_API int64_t gm_fs_close(int64_t f) { return GM_RET_ERR(_close((int)f) != 0); }

GM_API int64_t gm_fs_read(int64_t f, void *p, size_t n) {
    gm_flush();
    for (;;) {
        int r = _read((int)f, p, (unsigned)(n < GM_CHUNK ? n : GM_CHUNK));
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
}

GM_API int64_t gm_fs_write(int64_t f, const void *p, size_t n) {
    for (;;) {
        int r = _write((int)f, p, (unsigned)(n < GM_CHUNK ? n : GM_CHUNK));
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
}

GM_API int64_t gm_fs_seek(int64_t f, int64_t offset, uint32_t whence) {
    if (whence > 2 || (whence == 0 && offset < 0)) return gm_io_error(EINVAL);
    __int64 r = _lseeki64((int)f, (__int64)offset, whence == 0 ? SEEK_SET : whence == 1 ? SEEK_CUR : SEEK_END);
    return r < 0 ? gm_io_error(errno) : (int64_t)r;
}

static int64_t gm_attr_kind(DWORD attrs, DWORD tag) {
    if ((attrs & FILE_ATTRIBUTE_REPARSE_POINT) && (tag == IO_REPARSE_TAG_SYMLINK || tag == IO_REPARSE_TAG_MOUNT_POINT))
        return 2;
    return (attrs & FILE_ATTRIBUTE_DIRECTORY) ? 1 : 0;
}

static int64_t gm_stat_path(const void *path, size_t len, void *out, size_t n, bool follow) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    HANDLE h = CreateFileW(w, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | (follow ? 0 : FILE_FLAG_OPEN_REPARSE_POINT), NULL);
    DWORD err = GetLastError();
    if (h == INVALID_HANDLE_VALUE) {
        free(w);
        return gm_win_err(err);
    }
    BY_HANDLE_FILE_INFORMATION bi;
    BOOL ok = GetFileInformationByHandle(h, &bi);
    err = GetLastError();
    CloseHandle(h);
    if (!ok) {
        free(w);
        return gm_win_err(err);
    }
    DWORD tag = 0;
    if (!follow && (bi.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        WIN32_FIND_DATAW fd;
        HANDLE fh = FindFirstFileW(w, &fd);
        if (fh != INVALID_HANDLE_VALUE) {
            tag = fd.dwReserved0;
            FindClose(fh);
        }
    }
    free(w);
    uint64_t t = ((uint64_t)bi.ftLastWriteTime.dwHighDateTime << 32) | bi.ftLastWriteTime.dwLowDateTime;
    int64_t mtime = ((int64_t)t - 116444736000000000LL) * 100;
    int64_t size = (int64_t)(((uint64_t)bi.nFileSizeHigh << 32) | bi.nFileSizeLow);
    int64_t v[4] = {size, gm_attr_kind(bi.dwFileAttributes, tag), mtime,
                    (bi.dwFileAttributes & FILE_ATTRIBUTE_READONLY) ? 0444 : 0666};
    memcpy(out, v, sizeof(int64_t) * (n < 4 ? n : 4));
    return 0;
}

GM_API int64_t gm_fs_stat(const void *path, size_t len, void *out, size_t n) {
    return gm_stat_path(path, len, out, n, true);
}

GM_API int64_t gm_fs_lstat(const void *path, size_t len, void *out, size_t n) {
    return gm_stat_path(path, len, out, n, false);
}

GM_API int64_t gm_fs_remove(const void *path, size_t len) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    BOOL ok = DeleteFileW(w);
    DWORD err = GetLastError();
    if (!ok && err == ERROR_ACCESS_DENIED) {
        /* A read-only file can be removed on POSIX systems. */
        DWORD a = GetFileAttributesW(w);
        if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY) && !(a & FILE_ATTRIBUTE_DIRECTORY)) {
            SetFileAttributesW(w, a & ~(DWORD)FILE_ATTRIBUTE_READONLY);
            ok = DeleteFileW(w);
            if (!ok) SetFileAttributesW(w, a);
            err = GetLastError();
        }
    }
    free(w);
    return ok ? 0 : gm_win_err(err);
}

GM_API int64_t gm_fs_make_dir(const void *path, size_t len) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    BOOL ok = CreateDirectoryW(w, NULL);
    DWORD err = GetLastError();
    free(w);
    return ok ? 0 : gm_win_err(err);
}

GM_API int64_t gm_fs_remove_dir(const void *path, size_t len) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    BOOL ok = RemoveDirectoryW(w);
    DWORD err = GetLastError();
    free(w);
    return ok ? 0 : gm_win_err(err);
}

GM_API int64_t gm_fs_rename(const void *from, size_t from_len, const void *to, size_t to_len) {
    wchar_t *a = gm_wide(from, from_len), *b = gm_wide(to, to_len);
    BOOL ok = FALSE;
    DWORD err = ERROR_INVALID_PARAMETER;
    if (a && b) {
        ok = MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING);
        err = GetLastError();
    }
    free(a);
    free(b);
    return ok ? 0 : gm_win_err(err);
}

/* refs counts the table's reference and the calls in progress (guarded by gm_rt_lock). */
typedef struct { HANDLE h; WIN32_FIND_DATAW fd; bool pending; int refs; } gm_wdir;
static gm_table gm_dirs;

GM_API int64_t gm_fs_open_dir(const void *path, size_t len) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    size_t wl = wcslen(w);
    /* The path is turned into a search pattern below, so one that is empty or holds pattern
     * characters would list something other than the directory it names; none can exist. */
    if (wl == 0 || wcspbrk(w, L"*?<>\"|") != NULL) {
        free(w);
        return gm_io_error(ENOENT);
    }
    wchar_t *pat = (wchar_t *)malloc((wl + 3) * sizeof(wchar_t));
    if (pat == NULL) gm_trap("out of memory", NULL, 0, 0);
    memcpy(pat, w, wl * sizeof(wchar_t));
    if (wl > 0 && w[wl - 1] != L'\\' && w[wl - 1] != L'/') pat[wl++] = L'\\';
    pat[wl++] = L'*';
    pat[wl] = 0;
    free(w);
    gm_wdir *d = (gm_wdir *)malloc(sizeof *d);
    if (d == NULL) gm_trap("out of memory", NULL, 0, 0);
    d->h = FindFirstFileW(pat, &d->fd);
    DWORD err = GetLastError();
    free(pat);
    if (d->h == INVALID_HANDLE_VALUE) {
        free(d);
        return gm_win_err(err);
    }
    d->pending = true;
    d->refs = 1;
    int64_t h = gm_table_add(&gm_dirs, d);
    if (h == 0) gm_trap("out of memory", NULL, 0, 0);
    return h;
}

/* The directory of handle di, with a reference that gm_dir_put drops; NULL if di is not open. */
static gm_wdir *gm_dir(int64_t di) {
    gm_rt_acquire();
    gm_wdir *d = (gm_wdir *)gm_table_get(&gm_dirs, di);
    if (d != NULL) d->refs++;
    gm_rt_release();
    return d;
}

/* Drops a reference; the last one closes the directory. */
static void gm_dir_put(gm_wdir *d) {
    gm_rt_acquire();
    int last = --d->refs == 0;
    gm_rt_release();
    if (!last) return;
    FindClose(d->h);
    free(d);
}

static int64_t gm_next_entry(gm_wdir *d, void *p, size_t n);

GM_API int64_t gm_fs_next_entry(int64_t di, void *p, size_t n) {
    gm_wdir *d = gm_dir(di);
    if (d == NULL) return gm_io_error(EBADF);
    int64_t r = gm_next_entry(d, p, n);
    gm_dir_put(d);
    return r;
}

static int64_t gm_next_entry(gm_wdir *d, void *p, size_t n) {
    for (;;) {
        if (!d->pending) {
            if (!FindNextFileW(d->h, &d->fd)) {
                DWORD err = GetLastError();
                return err == ERROR_NO_MORE_FILES ? 0 : gm_win_err(err);
            }
        }
        d->pending = false;
        const wchar_t *name = d->fd.cFileName;
        if (wcscmp(name, L".") == 0 || wcscmp(name, L"..") == 0) continue;
        size_t len;
        char *u = gm_utf8(name, (int)wcslen(name), &len);
        if (len > n) {
            free(u);
            return gm_io_error(EINVAL);
        }
        memcpy(p, u, len);
        free(u);
        return (int64_t)len + (gm_attr_kind(d->fd.dwFileAttributes, d->fd.dwReserved0) << 32);
    }
}

GM_API int64_t gm_fs_close_dir(int64_t di) {
    gm_rt_acquire();
    gm_wdir *d = (gm_wdir *)gm_table_take(&gm_dirs, di);
    gm_rt_release();
    if (d == NULL) return gm_io_error(EBADF);
    gm_dir_put(d);
    return 0;
}

GM_API int64_t gm_fs_truncate(int64_t f, uint64_t size) {
    if (size > (uint64_t)INT64_MAX) return gm_io_error(EINVAL);
    errno_t e = _chsize_s((int)f, (__int64)size);
    return e != 0 ? gm_io_error(e) : 0;
}

GM_API int64_t gm_fs_sync(int64_t f) { return GM_RET_ERR(_commit((int)f) != 0); }

GM_API int64_t gm_fs_cwd(void *p, size_t n) {
    wchar_t tmp[32768];
    DWORD wl = GetCurrentDirectoryW(32768, tmp);
    if (wl == 0 || wl >= 32768) return gm_win_err(GetLastError());
    size_t len;
    char *u = gm_utf8(tmp, (int)wl, &len);
    if (len > n) {
        free(u);
        return gm_io_error(EINVAL);
    }
    memcpy(p, u, len);
    free(u);
    return (int64_t)len;
}

/* The path of an open handle, as UTF-8 without the `\\?\` prefix that GetFinalPathNameByHandleW
 * adds (`\\?\UNC\server\share` becomes `\\server\share`). */
GM_API int64_t gm_fs_canonical(const void *path, size_t len, void *p, size_t n) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    HANDLE h = CreateFileW(w, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                           FILE_FLAG_BACKUP_SEMANTICS, NULL);
    DWORD err = GetLastError();
    free(w);
    if (h == INVALID_HANDLE_VALUE) return gm_win_err(err);
    wchar_t tmp[32768];
    DWORD wl = GetFinalPathNameByHandleW(h, tmp, 32768, VOLUME_NAME_DOS);
    err = GetLastError();
    CloseHandle(h);
    if (wl == 0 || wl >= 32768) return gm_win_err(err);
    wchar_t *start = tmp;
    if (wl >= 8 && wcsncmp(tmp, L"\\\\?\\UNC\\", 8) == 0) {
        start = tmp + 6;
        start[0] = L'\\';
        wl -= 6;
    } else if (wl >= 4 && wcsncmp(tmp, L"\\\\?\\", 4) == 0) {
        start = tmp + 4;
        wl -= 4;
    }
    size_t ulen;
    char *u = gm_utf8(start, (int)wl, &ulen);
    if (ulen > n) {
        free(u);
        return gm_io_error(EINVAL);
    }
    memcpy(p, u, ulen);
    free(u);
    return (int64_t)ulen;
}

#ifndef FSCTL_GET_REPARSE_POINT
#define FSCTL_GET_REPARSE_POINT 0x000900A8
#endif
#ifndef ERROR_NOT_A_REPARSE_POINT
#define ERROR_NOT_A_REPARSE_POINT 4390L
#endif

/* The reparse data of a symbolic link or junction (the layout of REPARSE_DATA_BUFFER, which
 * the MinGW headers do not all declare). */
typedef struct {
    ULONG tag;
    USHORT data_len, reserved;
    USHORT subst_off, subst_len, print_off, print_len;
    union {
        struct { ULONG flags; WCHAR names[1]; } symlink;
        struct { WCHAR names[1]; } junction;
    } u;
} gm_reparse;

/* The target of a symbolic link or junction: its print name, or else its substitute name
 * without the `\??\` prefix. EINVAL if the path is not a link. */
GM_API int64_t gm_fs_read_link(const void *path, size_t len, void *p, size_t n) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    HANDLE h = CreateFileW(w, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, NULL);
    DWORD err = GetLastError();
    free(w);
    if (h == INVALID_HANDLE_VALUE) return gm_win_err(err);
    union { gm_reparse r; uint8_t raw[16 * 1024]; } buf;
    DWORD got = 0;
    BOOL ok = DeviceIoControl(h, FSCTL_GET_REPARSE_POINT, NULL, 0, buf.raw, sizeof buf.raw, &got, NULL);
    err = GetLastError();
    CloseHandle(h);
    if (!ok) return err == ERROR_NOT_A_REPARSE_POINT ? gm_io_error(EINVAL) : gm_win_err(err);
    const WCHAR *names;
    if (buf.r.tag == IO_REPARSE_TAG_SYMLINK) names = buf.r.u.symlink.names;
    else if (buf.r.tag == IO_REPARSE_TAG_MOUNT_POINT) names = buf.r.u.junction.names;
    else return gm_io_error(EINVAL);
    const WCHAR *t = names + buf.r.print_off / sizeof(WCHAR);
    size_t tl = buf.r.print_len / sizeof(WCHAR);
    if (tl == 0) {
        t = names + buf.r.subst_off / sizeof(WCHAR);
        tl = buf.r.subst_len / sizeof(WCHAR);
        if (tl >= 4 && wcsncmp(t, L"\\??\\", 4) == 0) {
            t += 4;
            tl -= 4;
        }
    }
    size_t ulen = 0;
    char *u = gm_utf8(t, (int)tl, &ulen);
    if (ulen > n) {
        free(u);
        return gm_io_error(EINVAL);
    }
    memcpy(p, u, ulen);
    free(u);
    return (int64_t)ulen;
}

#ifndef SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE
#define SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE 0x2
#endif

/* A link to a directory is made as one when the target (relative to the link's directory)
 * is a directory. Separators in the target become backslashes, which Windows requires. */
GM_API int64_t gm_fs_symlink(const void *target, size_t tlen, const void *path, size_t len) {
    wchar_t *t = gm_wide(target, tlen), *w = gm_wide(path, len);
    if (t == NULL || w == NULL) {
        free(t);
        free(w);
        return gm_io_error(EINVAL);
    }
    for (wchar_t *c = t; *c != 0; c++)
        if (*c == L'/') *c = L'\\';
    DWORD flags = SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE;
    bool absolute = wcslen(t) >= 2 && (t[1] == L':' || t[0] == L'\\');
    wchar_t *full = t;
    if (!absolute) {
        size_t wl = wcslen(w), cut = wl;
        while (cut > 0 && w[cut - 1] != L'\\' && w[cut - 1] != L'/') cut--;
        full = (wchar_t *)malloc((cut + wcslen(t) + 1) * sizeof(wchar_t));
        if (full == NULL) gm_trap("out of memory", NULL, 0, 0);
        memcpy(full, w, cut * sizeof(wchar_t));
        wcscpy(full + cut, t);
    }
    DWORD a = GetFileAttributesW(full);
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) flags |= SYMBOLIC_LINK_FLAG_DIRECTORY;
    if (full != t) free(full);
    BOOL ok = CreateSymbolicLinkW(w, t, flags);
    DWORD err = GetLastError();
    free(t);
    free(w);
    return ok ? 0 : gm_win_err(err);
}

/* Windows keeps no permission bits: only the owner-write bit counts, as the read-only attribute. */
GM_API int64_t gm_fs_set_mode(const void *path, size_t len, uint32_t mode) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    DWORD a = GetFileAttributesW(w);
    BOOL ok = FALSE;
    DWORD err = GetLastError();
    if (a != INVALID_FILE_ATTRIBUTES) {
        DWORD b = (mode & 0200) ? (a & ~(DWORD)FILE_ATTRIBUTE_READONLY) : (a | FILE_ATTRIBUTE_READONLY);
        if (b == 0) b = FILE_ATTRIBUTE_NORMAL;
        ok = b == a || SetFileAttributesW(w, b);
        err = GetLastError();
    }
    free(w);
    return ok ? 0 : gm_win_err(err);
}

GM_API int64_t gm_fs_set_modified(const void *path, size_t len, int64_t ns) {
    wchar_t *w = gm_wide(path, len);
    if (w == NULL) return gm_io_error(EINVAL);
    HANDLE h = CreateFileW(w, FILE_WRITE_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                           OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    DWORD err = GetLastError();
    free(w);
    if (h == INVALID_HANDLE_VALUE) return gm_win_err(err);
    int64_t t = ns / 100 + 116444736000000000LL;   /* 100 ns since 1601 */
    if (ns % 100 < 0) t -= 1;
    FILETIME ft;
    ft.dwLowDateTime = (DWORD)((uint64_t)t & 0xffffffffu);
    ft.dwHighDateTime = (DWORD)((uint64_t)t >> 32);
    BOOL ok = SetFileTime(h, NULL, NULL, &ft);
    err = GetLastError();
    CloseHandle(h);
    return ok ? 0 : gm_win_err(err);
}

/* Winsock must be started once per process before any socket call. */
static void gm_net_init(void) {
    static volatile LONG state;   /* 0 not started, 1 started */
    if (state) return;
    gm_rt_acquire();
    if (!state) {
        WSADATA d;
        WSAStartup(MAKEWORD(2, 2), &d);
        state = 1;
    }
    gm_rt_release();
}

/* Resolves host:port for a stream socket (passive: for listening). */
static struct addrinfo *gm_resolve(const void *host, size_t len, uint16_t port, bool passive, int64_t *err) {
    gm_net_init();
    char *h = gm_path(host, len);
    if (h == NULL) {
        *err = gm_io_error(EINVAL);
        return NULL;
    }
    char service[8];
    snprintf(service, sizeof service, "%u", (unsigned)port);
    struct addrinfo hints;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_flags = passive ? AI_PASSIVE : 0;
    struct addrinfo *res = NULL;
    int r = getaddrinfo(len ? h : NULL, service, &hints, &res);
    free(h);
    if (r != 0) {
        *err = -1000;
        return NULL;
    }
    return res;
}

/* A socket that a started process does not inherit. */
#ifndef WSA_FLAG_NO_HANDLE_INHERIT
#define WSA_FLAG_NO_HANDLE_INHERIT 0x80
#endif
static SOCKET gm_wsocket(const struct addrinfo *a) {
    return WSASocketW(a->ai_family, a->ai_socktype, a->ai_protocol, NULL, 0,
                      WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
}

GM_API int64_t gm_net_connect(const void *host, size_t len, uint16_t port) {
    gm_flush();
    int64_t err = 0;
    struct addrinfo *res = gm_resolve(host, len, port, false, &err);
    if (res == NULL) return err;
    SOCKET fd = INVALID_SOCKET;
    int e = 0;
    for (struct addrinfo *a = res; a != NULL; a = a->ai_next) {
        fd = gm_wsocket(a);
        if (fd == INVALID_SOCKET) { e = WSAGetLastError(); continue; }
        if (connect(fd, a->ai_addr, (int)a->ai_addrlen) == 0) break;
        e = WSAGetLastError();
        closesocket(fd);
        fd = INVALID_SOCKET;
    }
    freeaddrinfo(res);
    return fd == INVALID_SOCKET ? gm_wsa_err(e) : (int64_t)fd;
}

GM_API int64_t gm_net_listen(const void *host, size_t len, uint16_t port) {
    int64_t err = 0;
    struct addrinfo *res = gm_resolve(host, len, port, true, &err);
    if (res == NULL) return err;
    SOCKET fd = INVALID_SOCKET;
    int e = 0;
    for (struct addrinfo *a = res; a != NULL; a = a->ai_next) {
        fd = gm_wsocket(a);
        if (fd == INVALID_SOCKET) { e = WSAGetLastError(); continue; }
        /* No SO_REUSEADDR: on Windows it would let another socket take over a used port. */
        if (bind(fd, a->ai_addr, (int)a->ai_addrlen) == 0 && listen(fd, 128) == 0) break;
        e = WSAGetLastError();
        closesocket(fd);
        fd = INVALID_SOCKET;
    }
    freeaddrinfo(res);
    return fd == INVALID_SOCKET ? gm_wsa_err(e) : (int64_t)fd;
}

GM_API int64_t gm_net_local_port(int64_t h) {
    struct sockaddr_storage a;
    int n = sizeof a;
    if (getsockname((SOCKET)h, (struct sockaddr *)&a, &n) != 0) return gm_wsa_err(WSAGetLastError());
    if (a.ss_family == AF_INET) return ntohs(((struct sockaddr_in *)&a)->sin_port);
    if (a.ss_family == AF_INET6) return ntohs(((struct sockaddr_in6 *)&a)->sin6_port);
    return gm_io_error(EINVAL);
}

GM_API int64_t gm_net_accept(int64_t h) {
    gm_flush();
    for (;;) {
        SOCKET fd = accept((SOCKET)h, NULL, NULL);
        if (fd != INVALID_SOCKET) {
            SetHandleInformation((HANDLE)fd, HANDLE_FLAG_INHERIT, 0);
            return (int64_t)fd;
        }
        int e = WSAGetLastError();
        if (e != WSAEINTR) return gm_wsa_err(e);
    }
}

/* A timed-out blocking call fails with WSAETIMEDOUT; sockets are never non-blocking. */
static int64_t gm_net_error(int e) {
    return e == WSAEWOULDBLOCK ? gm_io_error(ETIMEDOUT) : gm_wsa_err(e);
}

GM_API int64_t gm_net_send(int64_t h, const void *p, size_t n) {
    for (;;) {
        int r = send((SOCKET)h, (const char *)p, (int)(n < GM_CHUNK ? n : GM_CHUNK), 0);
        if (r >= 0) return (int64_t)r;
        int e = WSAGetLastError();
        if (e != WSAEINTR) return gm_net_error(e);
    }
}

GM_API int64_t gm_net_recv(int64_t h, void *p, size_t n) {
    gm_flush();
    for (;;) {
        int r = recv((SOCKET)h, (char *)p, (int)(n < GM_CHUNK ? n : GM_CHUNK), 0);
        if (r >= 0) return (int64_t)r;
        int e = WSAGetLastError();
        if (e == WSAECONNRESET) return gm_io_error(ECONNRESET);
        if (e != WSAEINTR) return gm_net_error(e);
    }
}

GM_API int64_t gm_net_close(int64_t h) { return closesocket((SOCKET)h) != 0 ? gm_wsa_err(WSAGetLastError()) : 0; }

GM_API int64_t gm_net_shutdown(int64_t h, uint32_t how) {
    /* SD_RECEIVE, SD_SEND and SD_BOTH are 0, 1 and 2. */
    return shutdown((SOCKET)h, how == 0 ? SD_RECEIVE : how == 1 ? SD_SEND : SD_BOTH) != 0
               ? gm_wsa_err(WSAGetLastError()) : 0;
}

static int gm_set_timeout(SOCKET fd, int opt, uint64_t ns) {
    DWORD ms = (DWORD)(ns / 1000000u);
    if (ns > 0 && ms == 0) ms = 1;   /* zero would mean no timeout */
    return setsockopt(fd, SOL_SOCKET, opt, (const char *)&ms, sizeof ms);
}

GM_API int64_t gm_net_set_timeouts(int64_t h, uint64_t recv_ns, uint64_t send_ns) {
    if (gm_set_timeout((SOCKET)h, SO_RCVTIMEO, recv_ns) != 0) return gm_wsa_err(WSAGetLastError());
    return gm_set_timeout((SOCKET)h, SO_SNDTIMEO, send_ns) != 0 ? gm_wsa_err(WSAGetLastError()) : 0;
}

GM_API int64_t gm_net_peer(int64_t h, void *p, size_t n) {
    struct sockaddr_storage a;
    int al = sizeof a;
    if (getpeername((SOCKET)h, (struct sockaddr *)&a, &al) != 0) return gm_wsa_err(WSAGetLastError());
    char text[INET6_ADDRSTRLEN + 16];
    int len;
    if (a.ss_family == AF_INET) {
        struct sockaddr_in *s = (struct sockaddr_in *)&a;
        char host[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &s->sin_addr, host, sizeof host);
        len = snprintf(text, sizeof text, "%s:%u", host, (unsigned)ntohs(s->sin_port));
    } else if (a.ss_family == AF_INET6) {
        struct sockaddr_in6 *s = (struct sockaddr_in6 *)&a;
        char host[INET6_ADDRSTRLEN];
        inet_ntop(AF_INET6, &s->sin6_addr, host, sizeof host);
        len = snprintf(text, sizeof text, "[%s]:%u", host, (unsigned)ntohs(s->sin6_port));
    } else {
        return gm_io_error(EINVAL);
    }
    if (len < 0 || (size_t)len > n) return gm_io_error(EINVAL);
    memcpy(p, text, (size_t)len);
    return len;
}

#endif /* !GM_FREESTANDING && _WIN32 */
