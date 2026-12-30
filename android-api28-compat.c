// Bionic API 28 + Termux compatibility shim for unmodified anomalyco/blood
// when cross-compiling blood.drive.main for aarch64-unknown-linux-android28.
//
// Link flags:
//   -Wl,--wrap=open -Wl,--wrap=openat -Wl,--wrap=lstat
//   -Wl,--wrap=mkdir -Wl,--wrap=unlink -Wl,--wrap=rmdir
//   -Wl,--wrap=faccessat
#define _GNU_SOURCE
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <unistd.h>

extern int __real_open(const char *path, int flags, ...);
extern int __real_openat(int dirfd, const char *path, int flags, ...);
extern int __real_lstat(const char *path, struct stat *buf);
extern int __real_mkdir(const char *path, mode_t mode);
extern int __real_unlink(const char *path);
extern int __real_rmdir(const char *path);
extern int __real_faccessat(int dirfd, const char *path, int mode, int flags);

// Remap "/tmp" and "/tmp/..." to $TMPDIR (defaulting to Termux's tmp dir).
// Returns NULL with errno = ENAMETOOLONG if the remapped path exceeds PATH_MAX.
static const char *remap_tmp(const char *path, char *buf, size_t bufsz) {
    if (!path) return path;
    if (strcmp(path, "/tmp") == 0 || strncmp(path, "/tmp/", 5) == 0) {
        const char *tmp = getenv("TMPDIR");
        if (!tmp || tmp[0] != '/') tmp = "/data/data/com.termux/files/usr/tmp";
        size_t tlen = strlen(tmp);
        while (tlen > 1 && tmp[tlen - 1] == '/') tlen--;
        const char *rest = (path[4] == '\0') ? "" : (path + 4);
        size_t rlen = strlen(rest);
        if (tlen + rlen + 1 > bufsz) {
            errno = ENAMETOOLONG;
            return NULL;
        }
        memcpy(buf, tmp, tlen);
        memcpy(buf + tlen, rest, rlen + 1);
        return buf;
    }
    return path;
}

static int needs_mode(int flags) {
    return (flags & O_CREAT) != 0
#ifdef O_TMPFILE
        || (flags & O_TMPFILE) == O_TMPFILE
#endif
        ;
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
    char buf[PATH_MAX];
    const char *p = remap_tmp(path, buf, sizeof(buf));
    if (path && !p) return -1;
    int fd = has_mode ? __real_open(p, flags, mode) : __real_open(p, flags);
    if (fd < 0 && errno == EACCES && (flags & O_DIRECTORY) != 0 && (flags & O_ACCMODE) == O_RDONLY) {
        int saved_errno = errno;
        int path_flags = (flags & ~O_ACCMODE) | O_PATH;
        fd = __real_open(p, path_flags);
        if (fd < 0) errno = saved_errno;
    }
    return fd;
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
    char buf[PATH_MAX];
    const char *p = (dirfd == AT_FDCWD || (path && path[0] == '/'))
        ? remap_tmp(path, buf, sizeof(buf))
        : path;
    if (path && !p) return -1;
    int fd = has_mode ? __real_openat(dirfd, p, flags, mode) : __real_openat(dirfd, p, flags);
    if (fd < 0 && errno == EACCES && (flags & O_DIRECTORY) != 0 && (flags & O_ACCMODE) == O_RDONLY) {
        int saved_errno = errno;
        int path_flags = (flags & ~O_ACCMODE) | O_PATH;
        fd = __real_openat(dirfd, p, path_flags);
        if (fd < 0) errno = saved_errno;
    }
    return fd;
}

int __wrap_lstat(const char *path, struct stat *st) {
    char buf[PATH_MAX];
    const char *p = remap_tmp(path, buf, sizeof(buf));
    if (path && !p) return -1;
    return __real_lstat(p, st);
}

int __wrap_mkdir(const char *path, mode_t mode) {
    char buf[PATH_MAX];
    const char *p = remap_tmp(path, buf, sizeof(buf));
    if (path && !p) return -1;
    return __real_mkdir(p, mode);
}

int __wrap_unlink(const char *path) {
    char buf[PATH_MAX];
    const char *p = remap_tmp(path, buf, sizeof(buf));
    if (path && !p) return -1;
    return __real_unlink(p);
}

int __wrap_rmdir(const char *path) {
    char buf[PATH_MAX];
    const char *p = remap_tmp(path, buf, sizeof(buf));
    if (path && !p) return -1;
    return __real_rmdir(p);
}

int __wrap_faccessat(int dirfd, const char *path, int mode, int flags) {
    char buf[PATH_MAX];
    const char *p = (dirfd == AT_FDCWD || (path && path[0] == '/'))
        ? remap_tmp(path, buf, sizeof(buf))
        : path;
    if (path && !p) return -1;
    int rc = __real_faccessat(dirfd, p, mode, flags);
    if (rc != 0 && (errno == EINVAL || errno == EOPNOTSUPP || errno == ENOSYS)) {
        // Bionic's <linux/fcntl.h> defines AT_EACCESS as 0, so include glibc's
        // raw 0x200 bit while keeping unrelated flags (e.g. AT_EMPTY_PATH).
        int eaccess_mask = AT_EACCESS | 0x200;
        int unsupported_mask = AT_EACCESS | AT_SYMLINK_NOFOLLOW | 0x200;
        if ((flags & eaccess_mask) != 0 && (flags & AT_SYMLINK_NOFOLLOW) != 0) {
            rc = __real_faccessat(dirfd, p, mode, flags & ~eaccess_mask);
            if (rc == 0 || (errno != EINVAL && errno != EOPNOTSUPP && errno != ENOSYS)) {
                return rc;
            }
        }
        // Final fallback intentionally drops AT_SYMLINK_NOFOLLOW on kernels/Bionic
        // that reject it (this follows symlinks, including dangling ones).
        if ((flags & unsupported_mask) != 0) {
            rc = __real_faccessat(dirfd, p, mode, flags & ~unsupported_mask);
        }
    }
    return rc;
}

#if !defined(__ANDROID_API__) || __ANDROID_API__ < 34
ssize_t copy_file_range(int fd_in, off64_t *off_in,
                        int fd_out, off64_t *off_out,
                        size_t len, unsigned int flags) {
#ifdef __NR_copy_file_range
    return syscall(__NR_copy_file_range, fd_in, off_in, fd_out, off_out, len, flags);
#else
    (void)fd_in;
    (void)off_in;
    (void)fd_out;
    (void)off_out;
    (void)len;
    (void)flags;
    errno = ENOSYS;
    return -1;
#endif
}
#endif

#if !defined(__ANDROID_API__) || __ANDROID_API__ < 29
int getloadavg(double loadavg[], int nelem) {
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
int memfd_create(const char *name, unsigned int flags) {
#ifdef __NR_memfd_create
    return (int)syscall(__NR_memfd_create, name, flags);
#else
    (void)name;
    (void)flags;
    errno = ENOSYS;
    return -1;
#endif
}
#endif
