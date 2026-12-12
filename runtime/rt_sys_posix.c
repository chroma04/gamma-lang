/* Gamma runtime: POSIX and WASI system services (In, Clock, Rand, Fs, Net). */

#if !defined(GM_FREESTANDING) && !defined(_WIN32)
GM_API int64_t gm_sys_read(void *p, size_t n) {
    gm_flush();
    for (;;) {
        ssize_t r = read(0, p, n);
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
}

GM_API uint64_t gm_clock_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec;
}

GM_API int64_t gm_clock_wall(void) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    return (int64_t)t.tv_sec * 1000000000 + (int64_t)t.tv_nsec;
}

GM_API void gm_clock_sleep(uint64_t ns) {
    gm_flush();
    struct timespec t = {(time_t)(ns / 1000000000u), (long)(ns % 1000000000u)}, rest;
    while (nanosleep(&t, &rest) != 0 && errno == EINTR) t = rest;
}

#ifdef GM_WASI
GM_API void gm_rand_fill(void *vp, size_t n) {
    uint8_t *p = (uint8_t *)vp;
    while (n > 0) {
        size_t k = n < 256 ? n : 256;   /* getentropy's limit per call */
        if (getentropy(p, k) != 0) gm_trap("cannot read random bytes", NULL, 0, 0);
        p += k;
        n -= k;
    }
}
#else
GM_API void gm_rand_fill(void *vp, size_t n) {
    static int fd = -1;
    uint8_t *p = (uint8_t *)vp;
    gm_rt_acquire();
    if (fd < 0) fd = open("/dev/urandom", O_RDONLY | O_CLOEXEC);
    gm_rt_release();
    while (n > 0) {
        ssize_t r = fd < 0 ? -1 : read(fd, p, n);
        if (r <= 0) {
            if (r < 0 && errno == EINTR) continue;
            gm_trap("cannot read random bytes", NULL, 0, 0);
        }
        p += r;
        n -= (size_t)r;
    }
}
#endif


GM_API int64_t gm_fs_open(const void *path, size_t len, uint32_t flags) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    int rw = (flags & GM_FS_READ) && (flags & (GM_FS_WRITE | GM_FS_APPEND)) ? O_RDWR
             : (flags & (GM_FS_WRITE | GM_FS_APPEND)) ? O_WRONLY : O_RDONLY;
    int f = rw | O_CLOEXEC;
    if (flags & GM_FS_APPEND) f |= O_APPEND;
    if (flags & GM_FS_CREATE) f |= O_CREAT;
    if (flags & GM_FS_EXCLUSIVE) f |= O_CREAT | O_EXCL;
    if (flags & GM_FS_TRUNCATE) f |= O_TRUNC;
    int fd = open(s, f, 0666);
    int err = errno;
    free(s);
    return fd < 0 ? gm_io_error(err) : (int64_t)fd;
}

GM_API int64_t gm_fs_close(int64_t f) { return GM_RET_ERR(close((int)f) != 0); }

GM_API int64_t gm_fs_read(int64_t f, void *p, size_t n) {
    gm_flush();
    for (;;) {
        ssize_t r = read((int)f, p, n);
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
}

GM_API int64_t gm_fs_write(int64_t f, const void *p, size_t n) {
    for (;;) {
        ssize_t r = write((int)f, p, n);
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_io_error(errno);
    }
}

GM_API int64_t gm_fs_seek(int64_t f, int64_t offset, uint32_t whence) {
    if (whence > 2 || (whence == 0 && offset < 0)) return gm_io_error(EINVAL);
    off_t r = lseek((int)f, (off_t)offset, whence == 0 ? SEEK_SET : whence == 1 ? SEEK_CUR : SEEK_END);
    return r < 0 ? gm_io_error(errno) : (int64_t)r;
}

static int64_t gm_mode_kind(mode_t mode) {
    return S_ISREG(mode) ? 0 : S_ISDIR(mode) ? 1 : S_ISLNK(mode) ? 2 : 3;
}

static int64_t gm_stat_path(const void *path, size_t len, void *out, size_t n, bool follow) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    struct stat st;
    int r = follow ? stat(s, &st) : lstat(s, &st);
    int err = errno;
    free(s);
    if (r != 0) return gm_io_error(err);
#if defined(__APPLE__)
    int64_t mtime = (int64_t)st.st_mtimespec.tv_sec * 1000000000 + st.st_mtimespec.tv_nsec;
#else
    int64_t mtime = (int64_t)st.st_mtim.tv_sec * 1000000000 + st.st_mtim.tv_nsec;
#endif
    int64_t v[4] = {(int64_t)st.st_size, gm_mode_kind(st.st_mode), mtime, (int64_t)(st.st_mode & 07777)};
    memcpy(out, v, sizeof(int64_t) * (n < 4 ? n : 4));
    return 0;
}

GM_API int64_t gm_fs_stat(const void *path, size_t len, void *out, size_t n) {
    return gm_stat_path(path, len, out, n, true);
}

GM_API int64_t gm_fs_lstat(const void *path, size_t len, void *out, size_t n) {
    return gm_stat_path(path, len, out, n, false);
}

/* Calls f on the NUL-terminated copy of a path. */
static int64_t gm_path_call(const void *path, size_t len, int (*f)(const char *)) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    int r = f(s);
    int err = errno;
    free(s);
    return r != 0 ? gm_io_error(err) : 0;
}

static int gm_mkdir(const char *s) { return mkdir(s, 0777); }

GM_API int64_t gm_fs_remove(const void *path, size_t len) { return gm_path_call(path, len, unlink); }
GM_API int64_t gm_fs_make_dir(const void *path, size_t len) { return gm_path_call(path, len, gm_mkdir); }
GM_API int64_t gm_fs_remove_dir(const void *path, size_t len) { return gm_path_call(path, len, rmdir); }

GM_API int64_t gm_fs_rename(const void *from, size_t from_len, const void *to, size_t to_len) {
    char *a = gm_path(from, from_len), *b = gm_path(to, to_len);
    int r = a && b ? rename(a, b) : -1;
    int err = a && b ? errno : EINVAL;
    free(a);
    free(b);
    return r != 0 ? gm_io_error(err) : 0;
}

/* An open directory; refs counts the table's reference and the calls in progress. */
typedef struct {
    DIR *d;
    int refs;   /* guarded by gm_rt_lock */
} gm_pdir;
static gm_table gm_dirs;

GM_API int64_t gm_fs_open_dir(const void *path, size_t len) {
    /* No directory has the empty name (WASI's opendir would open the current one). */
    if (len == 0) return gm_io_error(ENOENT);
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    DIR *d = opendir(s);
    int err = errno;
    free(s);
    if (d == NULL) return gm_io_error(err);
    gm_pdir *e = (gm_pdir *)malloc(sizeof *e);
    if (e == NULL) gm_trap("out of memory", NULL, 0, 0);
    e->d = d;
    e->refs = 1;
    int64_t h = gm_table_add(&gm_dirs, e);
    if (h == 0) gm_trap("out of memory", NULL, 0, 0);
    return h;
}

/* The directory of handle d, with a reference that gm_dir_put drops; NULL if d is not open. */
static gm_pdir *gm_dir(int64_t d) {
    gm_rt_acquire();
    gm_pdir *e = (gm_pdir *)gm_table_get(&gm_dirs, d);
    if (e != NULL) e->refs++;
    gm_rt_release();
    return e;
}

/* Drops a reference; the last one closes the directory (and returns closedir's result). */
static int gm_dir_put(gm_pdir *e) {
    gm_rt_acquire();
    int last = --e->refs == 0;
    gm_rt_release();
    if (!last) return 0;
    int r = closedir(e->d), en = errno;
    free(e);
    errno = en;
    return r;
}

static int64_t gm_next_entry(DIR *dir, void *p, size_t n);

GM_API int64_t gm_fs_next_entry(int64_t d, void *p, size_t n) {
    gm_pdir *e = gm_dir(d);
    if (e == NULL) return gm_io_error(EBADF);
    int64_t r = gm_next_entry(e->d, p, n);
    gm_dir_put(e);
    return r;
}

static int64_t gm_next_entry(DIR *dir, void *p, size_t n) {
    for (;;) {
        errno = 0;
        struct dirent *e = readdir(dir);
        if (e == NULL) return errno ? gm_io_error(errno) : 0;
        if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
        size_t len = strlen(e->d_name);
        if (len > n) return gm_io_error(EINVAL);
        int64_t kind;
        switch (e->d_type) {
        case DT_REG: kind = 0; break;
        case DT_DIR: kind = 1; break;
        case DT_LNK: kind = 2; break;
        case DT_UNKNOWN: {
            struct stat st;
            if (fstatat(dirfd(dir), e->d_name, &st, AT_SYMLINK_NOFOLLOW) != 0) return gm_io_error(errno);
            kind = gm_mode_kind(st.st_mode);
            break;
        }
        default: kind = 3;
        }
        memcpy(p, e->d_name, len);
        return (int64_t)len + (kind << 32);
    }
}

GM_API int64_t gm_fs_close_dir(int64_t d) {
    gm_rt_acquire();
    gm_pdir *e = (gm_pdir *)gm_table_take(&gm_dirs, d);
    gm_rt_release();
    if (e == NULL) return gm_io_error(EBADF);
    return GM_RET_ERR(gm_dir_put(e) != 0);
}

GM_API int64_t gm_fs_truncate(int64_t f, uint64_t size) {
    if (size > (uint64_t)INT64_MAX) return gm_io_error(EINVAL);
    return GM_RET_ERR(ftruncate((int)f, (off_t)size) != 0);
}

GM_API int64_t gm_fs_sync(int64_t f) { return GM_RET_ERR(fsync((int)f) != 0); }

GM_API int64_t gm_fs_cwd(void *p, size_t n) {
    size_t cap = 4096;
    for (;;) {
        char *tmp = (char *)malloc(cap);
        if (tmp == NULL) return gm_io_error(ENOMEM);
        if (getcwd(tmp, cap) != NULL) {
            size_t len = strlen(tmp);
            int64_t r = (int64_t)len;
            if (len > n) r = gm_io_error(EINVAL);
            else if (len > 0) memcpy(p, tmp, len);
            free(tmp);
            return r;
        }
        int e = errno;
        free(tmp);
        if (e != ERANGE) return gm_io_error(e);
        cap *= 2;
    }
}

#ifdef GM_WASI
GM_API int64_t gm_fs_canonical(const void *path, size_t len, void *p, size_t n) {
    (void)path; (void)len; (void)p; (void)n;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_fs_read_link(const void *path, size_t len, void *p, size_t n) {
    (void)path; (void)len; (void)p; (void)n;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_fs_symlink(const void *target, size_t tlen, const void *path, size_t len) {
    (void)target; (void)tlen; (void)path; (void)len;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_fs_set_mode(const void *path, size_t len, uint32_t mode) {
    (void)path; (void)len; (void)mode;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_fs_set_modified(const void *path, size_t len, int64_t ns) {
    (void)path; (void)len; (void)ns;
    return gm_io_error(ENOTSUP);
}
#else
GM_API int64_t gm_fs_canonical(const void *path, size_t len, void *p, size_t n) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    char *r = len == 0 ? NULL : realpath(s, NULL);
    int err = len == 0 ? ENOENT : errno;
    free(s);
    if (r == NULL) return gm_io_error(err);
    size_t rl = strlen(r);
    int64_t res = (int64_t)rl;
    if (rl > n) res = gm_io_error(EINVAL);
    else if (rl > 0) memcpy(p, r, rl);
    free(r);
    return res;
}

GM_API int64_t gm_fs_read_link(const void *path, size_t len, void *p, size_t n) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    char *tmp = (char *)malloc(n + 1);
    if (tmp == NULL) gm_trap("out of memory", NULL, 0, 0);
    ssize_t r = readlink(s, tmp, n + 1);
    int err = errno;
    free(s);
    int64_t res;
    if (r < 0) res = gm_io_error(err);
    else if ((size_t)r > n) res = gm_io_error(EINVAL);
    else {
        if (r > 0) memcpy(p, tmp, (size_t)r);
        res = (int64_t)r;
    }
    free(tmp);
    return res;
}

GM_API int64_t gm_fs_symlink(const void *target, size_t tlen, const void *path, size_t len) {
    char *t = gm_path(target, tlen), *s = gm_path(path, len);
    int r = t && s ? symlink(t, s) : -1;
    int err = t && s ? errno : EINVAL;
    free(t);
    free(s);
    return r != 0 ? gm_io_error(err) : 0;
}

GM_API int64_t gm_fs_set_mode(const void *path, size_t len, uint32_t mode) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    int r = chmod(s, (mode_t)(mode & 07777));
    int err = errno;
    free(s);
    return r != 0 ? gm_io_error(err) : 0;
}

GM_API int64_t gm_fs_set_modified(const void *path, size_t len, int64_t ns) {
    char *s = gm_path(path, len);
    if (s == NULL) return gm_io_error(EINVAL);
    int64_t sec = ns / 1000000000, nsec = ns % 1000000000;
    if (nsec < 0) {
        nsec += 1000000000;
        sec -= 1;
    }
    struct timespec t[2];
    t[0].tv_sec = 0;
    t[0].tv_nsec = UTIME_OMIT;   /* the access time stays */
    t[1].tv_sec = (time_t)sec;
    t[1].tv_nsec = (long)nsec;
    int r = utimensat(AT_FDCWD, s, t, 0);
    int err = errno;
    free(s);
    return r != 0 ? gm_io_error(err) : 0;
}
#endif

#ifdef GM_WASI
/* WASI offers no sockets to open: every operation of the Net effect fails with
 * IoError.Unsupported. */
GM_API int64_t gm_net_connect(const void *host, size_t len, uint16_t port) {
    (void)host; (void)len; (void)port;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_net_listen(const void *host, size_t len, uint16_t port) {
    (void)host; (void)len; (void)port;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_net_local_port(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_net_accept(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_net_send(int64_t h, const void *p, size_t n) { (void)h; (void)p; (void)n; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_net_recv(int64_t h, void *p, size_t n) { (void)h; (void)p; (void)n; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_net_close(int64_t h) { (void)h; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_net_shutdown(int64_t h, uint32_t how) { (void)h; (void)how; return gm_io_error(ENOTSUP); }
GM_API int64_t gm_net_set_timeouts(int64_t h, uint64_t recv_ns, uint64_t send_ns) {
    (void)h; (void)recv_ns; (void)send_ns;
    return gm_io_error(ENOTSUP);
}
GM_API int64_t gm_net_peer(int64_t h, void *p, size_t n) { (void)h; (void)p; (void)n; return gm_io_error(ENOTSUP); }
#else
/* Resolves host:port for a stream socket (passive: for listening). */
static struct addrinfo *gm_resolve(const void *host, size_t len, uint16_t port, bool passive, int64_t *err) {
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

/* Sockets are close-on-exec, like files and pipes: a started process inherits none. */
#if defined(__linux__) && !defined(__FILC__)
#define GM_SOCK_CLOEXEC SOCK_CLOEXEC
#else
#define GM_SOCK_CLOEXEC 0
#endif

static int gm_socket(const struct addrinfo *a) {
    int fd = socket(a->ai_family, a->ai_socktype | GM_SOCK_CLOEXEC, a->ai_protocol);
    if (fd < 0) return fd;
#if !defined(__linux__) || defined(__FILC__)
    fcntl(fd, F_SETFD, FD_CLOEXEC);
#endif
#if defined(SO_NOSIGPIPE)
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
    return fd;
}

GM_API int64_t gm_net_connect(const void *host, size_t len, uint16_t port) {
    gm_flush();
    int64_t err = 0;
    struct addrinfo *res = gm_resolve(host, len, port, false, &err);
    if (res == NULL) return err;
    int fd = -1, e = 0;
    for (struct addrinfo *a = res; a != NULL; a = a->ai_next) {
        fd = gm_socket(a);
        if (fd < 0) { e = errno; continue; }
        int r = connect(fd, a->ai_addr, a->ai_addrlen);
        if (r != 0 && errno == EINTR) {
            /* The connection goes on in the background: wait for it to finish, and ask how. */
            struct pollfd pf = {.fd = fd, .events = POLLOUT};
            int w;
            do w = poll(&pf, 1, -1); while (w < 0 && errno == EINTR);
            int soerr = 0;
            socklen_t sl = sizeof soerr;
            if (w < 0) {
                soerr = errno;
            } else if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &soerr, &sl) != 0) {
                soerr = errno;
            }
            errno = soerr;
            r = soerr == 0 ? 0 : -1;
        }
        if (r == 0) break;
        e = errno;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    return fd < 0 ? gm_io_error(e) : (int64_t)fd;
}

GM_API int64_t gm_net_listen(const void *host, size_t len, uint16_t port) {
    int64_t err = 0;
    struct addrinfo *res = gm_resolve(host, len, port, true, &err);
    if (res == NULL) return err;
    int fd = -1, e = 0;
    for (struct addrinfo *a = res; a != NULL; a = a->ai_next) {
        fd = gm_socket(a);
        if (fd < 0) { e = errno; continue; }
        int one = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        if (bind(fd, a->ai_addr, a->ai_addrlen) == 0 && listen(fd, 128) == 0) break;
        e = errno;
        close(fd);
        fd = -1;
    }
    freeaddrinfo(res);
    return fd < 0 ? gm_io_error(e) : (int64_t)fd;
}

GM_API int64_t gm_net_local_port(int64_t h) {
    struct sockaddr_storage a;
    socklen_t n = sizeof a;
    if (getsockname((int)h, (struct sockaddr *)&a, &n) != 0) return gm_io_error(errno);
    if (a.ss_family == AF_INET) return ntohs(((struct sockaddr_in *)&a)->sin_port);
    if (a.ss_family == AF_INET6) return ntohs(((struct sockaddr_in6 *)&a)->sin6_port);
    return gm_io_error(EINVAL);
}

GM_API int64_t gm_net_accept(int64_t h) {
    gm_flush();
    for (;;) {
#if defined(__linux__) && !defined(__FILC__)
        int fd = accept4((int)h, NULL, NULL, SOCK_CLOEXEC);
#else
        int fd = accept((int)h, NULL, NULL);
#endif
        if (fd >= 0) {
#if !defined(__linux__) || defined(__FILC__)
            fcntl(fd, F_SETFD, FD_CLOEXEC);
#endif
#if defined(SO_NOSIGPIPE)
            int one = 1;
            setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
            return fd;
        }
        if (errno != EINTR) return gm_io_error(errno);
    }
}

/* A timed-out blocking call fails with EAGAIN; sockets are never non-blocking. */
static int64_t gm_net_error(int err) {
    return err == EAGAIN || err == EWOULDBLOCK ? gm_io_error(ETIMEDOUT) : gm_io_error(err);
}

GM_API int64_t gm_net_send(int64_t h, const void *p, size_t n) {
#if defined(MSG_NOSIGNAL)
    int flags = MSG_NOSIGNAL;
#else
    int flags = 0;
#endif
    for (;;) {
        ssize_t r = send((int)h, p, n, flags);
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_net_error(errno);
    }
}

GM_API int64_t gm_net_recv(int64_t h, void *p, size_t n) {
    gm_flush();
    for (;;) {
        ssize_t r = recv((int)h, p, n, 0);
        if (r >= 0) return (int64_t)r;
        if (errno != EINTR) return gm_net_error(errno);
    }
}

GM_API int64_t gm_net_close(int64_t h) { return GM_RET_ERR(close((int)h) != 0); }

GM_API int64_t gm_net_shutdown(int64_t h, uint32_t how) {
    return GM_RET_ERR(shutdown((int)h, how == 0 ? SHUT_RD : how == 1 ? SHUT_WR : SHUT_RDWR) != 0);
}

static int gm_set_timeout(int fd, int opt, uint64_t ns) {
    struct timeval tv;
    tv.tv_sec = (time_t)(ns / 1000000000u);
    tv.tv_usec = (suseconds_t)((ns % 1000000000u) / 1000u);
    if (ns > 0 && tv.tv_sec == 0 && tv.tv_usec == 0) tv.tv_usec = 1;   /* zero would mean no timeout */
    return setsockopt(fd, SOL_SOCKET, opt, &tv, sizeof tv);
}

GM_API int64_t gm_net_set_timeouts(int64_t h, uint64_t recv_ns, uint64_t send_ns) {
    if (gm_set_timeout((int)h, SO_RCVTIMEO, recv_ns) != 0) return gm_io_error(errno);
    return GM_RET_ERR(gm_set_timeout((int)h, SO_SNDTIMEO, send_ns) != 0);
}

GM_API int64_t gm_net_peer(int64_t h, void *p, size_t n) {
    struct sockaddr_storage a;
    socklen_t al = sizeof a;
    if (getpeername((int)h, (struct sockaddr *)&a, &al) != 0) return gm_io_error(errno);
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
#endif /* GM_WASI */
#endif /* !GM_FREESTANDING && !_WIN32 */
