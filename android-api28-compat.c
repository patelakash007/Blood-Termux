// Bionic API 28 + Termux compatibility shim for unmodified anomalyco/blood
// when cross-compiling blood.drive.main for aarch64-unknown-linux-android28.
//
// Link flags:
//   -Wl,--wrap=open -Wl,--wrap=openat -Wl,--wrap=lstat -Wl,--wrap=fstatat
//   -Wl,--wrap=mkdir -Wl,--wrap=mkdirat -Wl,--wrap=unlink -Wl,--wrap=unlinkat
//   -Wl,--wrap=rmdir -Wl,--wrap=rename -Wl,--wrap=renameat -Wl,--wrap=readlink
//   -Wl,--wrap=readlinkat -Wl,--wrap=symlinkat -Wl,--wrap=link -Wl,--wrap=linkat
//   -Wl,--wrap=chdir -Wl,--wrap=faccessat
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

extern int __real_open(const char *path, int flags, ...);
extern int __real_openat(int dirfd, const char *path, int flags, ...);
extern int __real_lstat(const char *path, struct stat *buf);
extern int __real_fstatat(int dirfd, const char *path, struct stat *buf, int flags);
extern int __real_mkdir(const char *path, mode_t mode);
extern int __real_mkdirat(int dirfd, const char *path, mode_t mode);
extern int __real_unlink(const char *path);
extern int __real_unlinkat(int dirfd, const char *path, int flags);
extern int __real_rmdir(const char *path);
extern int __real_rename(const char *oldpath, const char *newpath);
extern int __real_renameat(int olddirfd, const char *oldpath, int newdirfd, const char *newpath);
extern ssize_t __real_readlink(const char *path, char *buf, size_t bufsiz);
extern ssize_t __real_readlinkat(int dirfd, const char *path, char *buf, size_t bufsiz);
extern int __real_symlinkat(const char *target, int newdirfd, const char *linkpath);
extern int __real_link(const char *oldpath, const char *newpath);
extern int __real_linkat(int olddirfd, const char *oldpath, int newdirfd, const char *newpath, int flags);
extern int __real_chdir(const char *path);
extern int __real_faccessat(int dirfd, const char *path, int mode, int flags);

#if !defined(__ANDROID_API__) || __ANDROID_API__ < 34
static void *g_real_copy_file_range = NULL;
#endif
#if !defined(__ANDROID_API__) || __ANDROID_API__ < 29
static void *g_real_getloadavg = NULL;
#endif
#if !defined(__ANDROID_API__) || __ANDROID_API__ < 30
static void *g_real_memfd_create = NULL;
#endif

static const char k_default_tmpdir[] = "/data/data/com.termux/files/usr/tmp";
static char g_tmpdir[PATH_MAX];
static size_t g_tmpdir_len = 0;

__attribute__((constructor))
static void compat_init_tmpdir(void) {
    const char *tmp = getenv("TMPDIR");
    if (!tmp || tmp[0] != '/') {
        tmp = k_default_tmpdir;
    }
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') {
        len--;
    }
    if (len >= sizeof(g_tmpdir)) {
        tmp = k_default_tmpdir;
        len = sizeof(k_default_tmpdir) - 1;
    }
    memcpy(g_tmpdir, tmp, len);
    g_tmpdir[len] = '\0';
    g_tmpdir_len = len;
#if !defined(__ANDROID_API__) || __ANDROID_API__ < 34
    g_real_copy_file_range = dlsym(RTLD_NEXT, "copy_file_range");
#endif
#if !defined(__ANDROID_API__) || __ANDROID_API__ < 29
    g_real_getloadavg = dlsym(RTLD_NEXT, "getloadavg");
#endif
#if !defined(__ANDROID_API__) || __ANDROID_API__ < 30
    g_real_memfd_create = dlsym(RTLD_NEXT, "memfd_create");
#endif
    (void)dlerror();
}

static int is_tmp_path(const char *path) {
    return path != NULL &&
           path[0] == '/' && path[1] == 't' && path[2] == 'm' && path[3] == 'p' &&
           (path[4] == '\0' || path[4] == '/');
}

static int should_remap_at(int dirfd, const char *path) {
    return (dirfd == AT_FDCWD || (path != NULL && path[0] == '/')) && is_tmp_path(path);
}

// Remap "/tmp" and "/tmp/..." to the cached $TMPDIR (defaulting to Termux's tmp dir).
// Async-signal-safe: reads only the pre-cached buffer initialized at startup.
// Returns NULL with errno = ENAMETOOLONG if the remapped path exceeds bufsz.
static const char *remap_tmp_into(const char *path, char *buf, size_t bufsz) {
    const char *tmp = (g_tmpdir_len > 0) ? g_tmpdir : k_default_tmpdir;
    size_t tlen = (g_tmpdir_len > 0) ? g_tmpdir_len : (sizeof(k_default_tmpdir) - 1);
    const char *rest = (path[4] == '\0') ? "" : (path + 4);
    if (tlen == 1 && tmp[0] == '/' && rest[0] == '/') {
        rest++;
    }
    size_t rlen = strlen(rest);
    if (tlen >= bufsz || rlen >= bufsz - tlen) {
        errno = ENAMETOOLONG;
        return NULL;
    }
    memcpy(buf, tmp, tlen);
    memcpy(buf + tlen, rest, rlen + 1);
    return buf;
}

static int needs_mode(int flags) {
    return (flags & O_CREAT) != 0
#ifdef O_TMPFILE
        || (flags & O_TMPFILE) == O_TMPFILE
#endif
        ;
}

static int open_common(int is_at, int dirfd, const char *path, int flags, int has_mode, mode_t mode) {
    int fd = is_at
        ? (has_mode ? __real_openat(dirfd, path, flags, mode) : __real_openat(dirfd, path, flags))
        : (has_mode ? __real_open(path, flags, mode) : __real_open(path, flags));
    if (fd < 0 && errno == EACCES && !has_mode &&
        (flags & O_DIRECTORY) != 0 && (flags & O_ACCMODE) == O_RDONLY &&
        (flags & O_PATH) == 0) {
        int saved_errno = errno;
        int path_flags = (flags & (O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC)) | O_PATH;
        fd = is_at ? __real_openat(dirfd, path, path_flags) : __real_open(path, path_flags);
        if (fd < 0) errno = saved_errno;
    }
    return fd;
}

__attribute__((noinline))
static int open_slow(int is_at, int dirfd, const char *path, int flags, int has_mode, mode_t mode) {
    char buf[PATH_MAX];
    const char *p = remap_tmp_into(path, buf, sizeof(buf));
    if (!p) return -1;
    return open_common(is_at, dirfd, p, flags, has_mode, mode);
}

int __wrap_open(const char *path, int flags, ...) {
    mode_t mode = 0;
    int has_mode = needs_mode(flags);
    if (has_mode) {
        va_list ap;
        va_start(ap, flags);
        mode = (mode_t)va_arg(ap, int);
        va_end(ap);
    }
    if (is_tmp_path(path)) {
        return open_slow(0, AT_FDCWD, path, flags, has_mode, mode);
    }
    return open_common(0, AT_FDCWD, path, flags, has_mode, mode);
}

int __wrap_openat(int dirfd, const char *path, int flags, ...) {
    mode_t mode = 0;
    int has_mode = needs_mode(flags);
    if (has_mode) {
        va_list ap;
        va_start(ap, flags);
        mode = (mode_t)va_arg(ap, int);
        va_end(ap);
    }
    if (should_remap_at(dirfd, path)) {
        return open_slow(1, dirfd, path, flags, has_mode, mode);
    }
    return open_common(1, dirfd, path, flags, has_mode, mode);
}

__attribute__((noinline))
static int lstat_slow(const char *path, struct stat *st) {
    char buf[PATH_MAX];
    const char *p = remap_tmp_into(path, buf, sizeof(buf));
    if (!p) return -1;
    return __real_lstat(p, st);
}

int __wrap_lstat(const char *path, struct stat *st) {
    if (is_tmp_path(path)) {
        return lstat_slow(path, st);
    }
    return __real_lstat(path, st);
}

__attribute__((noinline))
static int fstatat_slow(int dirfd, const char *path, struct stat *st, int flags) {
    char buf[PATH_MAX];
    const char *p = remap_tmp_into(path, buf, sizeof(buf));
    if (!p) return -1;
    return __real_fstatat(dirfd, p, st, flags);
}

int __wrap_fstatat(int dirfd, const char *path, struct stat *st, int flags) {
    if (should_remap_at(dirfd, path)) {
        return fstatat_slow(dirfd, path, st, flags);
    }
    return __real_fstatat(dirfd, path, st, flags);
}

__attribute__((noinline))
static int mkdir_slow(const char *path, mode_t mode) {
    char buf[PATH_MAX];
    const char *p = remap_tmp_into(path, buf, sizeof(buf));
    if (!p) return -1;
    return __real_mkdir(p, mode);
}

int __wrap_mkdir(const char *path, mode_t mode) {
    if (is_tmp_path(path)) {
        return mkdir_slow(path, mode);
    }
    return __real_mkdir(path, mode);
}

__attribute__((noinline))
static int mkdirat_slow(int dirfd, const char *path, mode_t mode) {
    char buf[PATH_MAX];
    const char *p = remap_tmp_into(path, buf, sizeof(buf));
    if (!p) return -1;
    return __real_mkdirat(dirfd, p, mode);
}

int __wrap_mkdirat(int dirfd, const char *path, mode_t mode) {
    if (should_remap_at(dirfd, path)) {
        return mkdirat_slow(dirfd, path, mode);
    }
    return __real_mkdirat(dirfd, path, mode);
}

__attribute__((noinline))
static int unlink_slow(const char *path) {
    char buf[PATH_MAX];
    const char *p = remap_tmp_into(path, buf, sizeof(buf));
    if (!p) return -1;
    return __real_unlink(p);
}

int __wrap_unlink(const char *path) {
    if (is_tmp_path(path)) {
        return unlink_slow(path);
    }
    return __real_unlink(path);
}

__attribute__((noinline))
static int unlinkat_slow(int dirfd, const char *path, int flags) {
    char buf[PATH_MAX];
    const char *p = remap_tmp_into(path, buf, sizeof(buf));
    if (!p) return -1;
    return __real_unlinkat(dirfd, p, flags);
}

int __wrap_unlinkat(int dirfd, const char *path, int flags) {
    if (should_remap_at(dirfd, path)) {
        return unlinkat_slow(dirfd, path, flags);
    }
    return __real_unlinkat(dirfd, path, flags);
}

__attribute__((noinline))
static int rmdir_slow(const char *path) {
    char buf[PATH_MAX];
    const char *p = remap_tmp_into(path, buf, sizeof(buf));
    if (!p) return -1;
    return __real_rmdir(p);
}

int __wrap_rmdir(const char *path) {
    if (is_tmp_path(path)) {
        return rmdir_slow(path);
    }
    return __real_rmdir(path);
}

__attribute__((noinline))
static int rename_slow(const char *oldpath, const char *newpath) {
    char oldbuf[PATH_MAX];
    char newbuf[PATH_MAX];
    const char *op = oldpath;
    const char *np = newpath;
    if (is_tmp_path(oldpath)) {
        op = remap_tmp_into(oldpath, oldbuf, sizeof(oldbuf));
        if (!op) return -1;
    }
    if (is_tmp_path(newpath)) {
        np = remap_tmp_into(newpath, newbuf, sizeof(newbuf));
        if (!np) return -1;
    }
    return __real_rename(op, np);
}

int __wrap_rename(const char *oldpath, const char *newpath) {
    if (is_tmp_path(oldpath) || is_tmp_path(newpath)) {
        return rename_slow(oldpath, newpath);
    }
    return __real_rename(oldpath, newpath);
}

__attribute__((noinline))
static int renameat_slow(int olddirfd, const char *oldpath, int newdirfd, const char *newpath) {
    char oldbuf[PATH_MAX];
    char newbuf[PATH_MAX];
    const char *op = oldpath;
    const char *np = newpath;
    if (should_remap_at(olddirfd, oldpath)) {
        op = remap_tmp_into(oldpath, oldbuf, sizeof(oldbuf));
        if (!op) return -1;
    }
    if (should_remap_at(newdirfd, newpath)) {
        np = remap_tmp_into(newpath, newbuf, sizeof(newbuf));
        if (!np) return -1;
    }
    return __real_renameat(olddirfd, op, newdirfd, np);
}

int __wrap_renameat(int olddirfd, const char *oldpath, int newdirfd, const char *newpath) {
    if (should_remap_at(olddirfd, oldpath) || should_remap_at(newdirfd, newpath)) {
        return renameat_slow(olddirfd, oldpath, newdirfd, newpath);
    }
    return __real_renameat(olddirfd, oldpath, newdirfd, newpath);
}

__attribute__((noinline))
static ssize_t readlink_slow(const char *path, char *outbuf, size_t bufsiz) {
    char tmpbuf[PATH_MAX];
    const char *p = remap_tmp_into(path, tmpbuf, sizeof(tmpbuf));
    if (!p) return -1;
    return __real_readlink(p, outbuf, bufsiz);
}

ssize_t __wrap_readlink(const char *path, char *outbuf, size_t bufsiz) {
    if (is_tmp_path(path)) {
        return readlink_slow(path, outbuf, bufsiz);
    }
    return __real_readlink(path, outbuf, bufsiz);
}

__attribute__((noinline))
static ssize_t readlinkat_slow(int dirfd, const char *path, char *outbuf, size_t bufsiz) {
    char buf[PATH_MAX];
    const char *p = remap_tmp_into(path, buf, sizeof(buf));
    if (!p) return -1;
    return __real_readlinkat(dirfd, p, outbuf, bufsiz);
}

ssize_t __wrap_readlinkat(int dirfd, const char *path, char *outbuf, size_t bufsiz) {
    if (should_remap_at(dirfd, path)) return readlinkat_slow(dirfd, path, outbuf, bufsiz);
    return __real_readlinkat(dirfd, path, outbuf, bufsiz);
}

__attribute__((noinline))
static int symlinkat_slow(const char *target, int newdirfd, const char *linkpath) {
    char targetbuf[PATH_MAX];
    char linkbuf[PATH_MAX];
    const char *t = is_tmp_path(target) ? remap_tmp_into(target, targetbuf, sizeof(targetbuf)) : target;
    if (target && !t) return -1;
    const char *p = should_remap_at(newdirfd, linkpath) ? remap_tmp_into(linkpath, linkbuf, sizeof(linkbuf)) : linkpath;
    if (linkpath && !p) return -1;
    return __real_symlinkat(t, newdirfd, p);
}

int __wrap_symlinkat(const char *target, int newdirfd, const char *linkpath) {
    if (is_tmp_path(target) || should_remap_at(newdirfd, linkpath)) {
        return symlinkat_slow(target, newdirfd, linkpath);
    }
    return __real_symlinkat(target, newdirfd, linkpath);
}

__attribute__((noinline))
static int linkat_slow(int olddirfd, const char *oldpath, int newdirfd, const char *newpath, int flags) {
    char oldbuf[PATH_MAX];
    char newbuf[PATH_MAX];
    const char *oldp = should_remap_at(olddirfd, oldpath) ? remap_tmp_into(oldpath, oldbuf, sizeof(oldbuf)) : oldpath;
    if (oldpath && !oldp) return -1;
    const char *newp = should_remap_at(newdirfd, newpath) ? remap_tmp_into(newpath, newbuf, sizeof(newbuf)) : newpath;
    if (newpath && !newp) return -1;
    return __real_linkat(olddirfd, oldp, newdirfd, newp, flags);
}

int __wrap_linkat(int olddirfd, const char *oldpath, int newdirfd, const char *newpath, int flags) {
    if (should_remap_at(olddirfd, oldpath) || should_remap_at(newdirfd, newpath)) {
        return linkat_slow(olddirfd, oldpath, newdirfd, newpath, flags);
    }
    return __real_linkat(olddirfd, oldpath, newdirfd, newpath, flags);
}

__attribute__((noinline))
static int link_slow(const char *oldpath, const char *newpath) {
    char oldbuf[PATH_MAX];
    char newbuf[PATH_MAX];
    const char *oldp = is_tmp_path(oldpath) ? remap_tmp_into(oldpath, oldbuf, sizeof(oldbuf)) : oldpath;
    if (oldpath && !oldp) return -1;
    const char *newp = is_tmp_path(newpath) ? remap_tmp_into(newpath, newbuf, sizeof(newbuf)) : newpath;
    if (newpath && !newp) return -1;
    return __real_link(oldp, newp);
}

int __wrap_link(const char *oldpath, const char *newpath) {
    if (is_tmp_path(oldpath) || is_tmp_path(newpath)) return link_slow(oldpath, newpath);
    return __real_link(oldpath, newpath);
}

__attribute__((noinline))
static int chdir_slow(const char *path) {
    char buf[PATH_MAX];
    const char *p = remap_tmp_into(path, buf, sizeof(buf));
    if (!p) return -1;
    return __real_chdir(p);
}

int __wrap_chdir(const char *path) {
    if (is_tmp_path(path)) return chdir_slow(path);
    return __real_chdir(path);
}

static int faccessat_common(int dirfd, const char *path, int mode, int flags) {
    int rc = __real_faccessat(dirfd, path, mode, flags);
    if (rc != 0 && (errno == EINVAL || errno == EOPNOTSUPP || errno == ENOSYS)) {
        // Bionic's <linux/fcntl.h> defines AT_EACCESS as 0, so include glibc's
        // raw 0x200 bit while keeping unrelated flags (e.g. AT_EMPTY_PATH).
        int eaccess_mask = AT_EACCESS | 0x200;
        int unsupported_mask = AT_EACCESS | AT_SYMLINK_NOFOLLOW | 0x200;
        if ((flags & eaccess_mask) != 0 && (flags & AT_SYMLINK_NOFOLLOW) != 0) {
            rc = __real_faccessat(dirfd, path, mode, flags & ~eaccess_mask);
            if (rc == 0 || (errno != EINVAL && errno != EOPNOTSUPP && errno != ENOSYS)) {
                return rc;
            }
        }
        // Final fallback intentionally drops AT_SYMLINK_NOFOLLOW on kernels/Bionic
        // that reject it (this follows symlinks, including dangling ones).
        if ((flags & unsupported_mask) != 0) {
            rc = __real_faccessat(dirfd, path, mode, flags & ~unsupported_mask);
        }
    }
    return rc;
}

__attribute__((noinline))
static int faccessat_slow(int dirfd, const char *path, int mode, int flags) {
    char buf[PATH_MAX];
    const char *p = remap_tmp_into(path, buf, sizeof(buf));
    if (!p) return -1;
    return faccessat_common(dirfd, p, mode, flags);
}

int __wrap_faccessat(int dirfd, const char *path, int mode, int flags) {
    if (should_remap_at(dirfd, path)) {
        return faccessat_slow(dirfd, path, mode, flags);
    }
    return faccessat_common(dirfd, path, mode, flags);
}

// Resolve newer Bionic symbols via dlsym(RTLD_NEXT, ...) instead of issuing
// raw syscalls directly, because Android app seccomp-BPF policies terminate
// disallowed syscalls with SIGSYS rather than returning ENOSYS on Android 9-13.

#if !defined(__ANDROID_API__) || __ANDROID_API__ < 34
typedef ssize_t (*copy_file_range_fn)(int, off64_t *, int, off64_t *, size_t, unsigned int);

ssize_t copy_file_range(int fd_in, off64_t *off_in,
                        int fd_out, off64_t *off_out,
                        size_t len, unsigned int flags) {
    if (g_real_copy_file_range) {
        copy_file_range_fn fn = NULL;
        _Static_assert(sizeof(fn) == sizeof(g_real_copy_file_range),
                       "function pointer size mismatch");
        memcpy(&fn, &g_real_copy_file_range, sizeof(fn));
        if (fn && fn != copy_file_range) {
            return fn(fd_in, off_in, fd_out, off_out, len, flags);
        }
    }
    (void)fd_in;
    (void)off_in;
    (void)fd_out;
    (void)off_out;
    (void)len;
    (void)flags;
    errno = ENOSYS;
    return -1;
}
#endif

#if !defined(__ANDROID_API__) || __ANDROID_API__ < 29
typedef int (*getloadavg_fn)(double[], int);

int getloadavg(double loadavg[], int nelem) {
    if (g_real_getloadavg) {
        getloadavg_fn fn = NULL;
        _Static_assert(sizeof(fn) == sizeof(g_real_getloadavg),
                       "function pointer size mismatch");
        memcpy(&fn, &g_real_getloadavg, sizeof(fn));
        if (fn && fn != getloadavg) {
            return fn(loadavg, nelem);
        }
    }
    (void)loadavg;
    (void)nelem;
    errno = ENOSYS;
    return -1;
}
#endif

// Bionic does not ship dlinfo(3); RTLD_DI_LINKMAP backs off if a future API adds it.
#if !defined(RTLD_DI_LINKMAP)
int dlinfo(void *handle, int request, void *info) {
    (void)handle;
    (void)request;
    (void)info;
    errno = ENOSYS;
    return -1;
}
#endif

#if !defined(__ANDROID_API__) || __ANDROID_API__ < 30
typedef int (*memfd_create_fn)(const char *, unsigned int);

int memfd_create(const char *name, unsigned int flags) {
    if (g_real_memfd_create) {
        memfd_create_fn fn = NULL;
        _Static_assert(sizeof(fn) == sizeof(g_real_memfd_create),
                       "function pointer size mismatch");
        memcpy(&fn, &g_real_memfd_create, sizeof(fn));
        if (fn && fn != memfd_create) {
            return fn(name, flags);
        }
    }
    (void)name;
    (void)flags;
    errno = ENOSYS;
    return -1;
}
#endif
