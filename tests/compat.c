#define _GNU_SOURCE
#include "../android-api28-compat.c"
#include <assert.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

extern ssize_t copy_file_range(int, off64_t *, int, off64_t *, size_t, unsigned int);
extern int memfd_create(const char *, unsigned int);
extern int getloadavg(double[], int);
extern void *__real_dlsym(void *, const char *);
void *__wrap_dlsym(void *, const char *);
int __real_link(const char *, const char *);
int __real_linkat(int, const char *, int, const char *, int);

// Android may forbid hard links. Check their mapped arguments without asking
// the kernel to create one, while testing other path calls against real files.
static void assert_mapped(const char *path, const char *name) {
    char expected[4096];
    int n = snprintf(expected, sizeof(expected), "%s/compat/%s", getenv("TMPDIR"), name);
    assert(n > 0 && (size_t)n < sizeof(expected));
    assert(strcmp(path, expected) == 0);
}

int __real_link(const char *oldpath, const char *newpath) {
    assert_mapped(oldpath, "source");
    assert_mapped(newpath, "hard");
    return 0;
}

int __real_linkat(int olddirfd, const char *oldpath, int newdirfd, const char *newpath, int flags) {
    assert(olddirfd == newdirfd && flags == 0);
    if (olddirfd == AT_FDCWD) {
        assert_mapped(oldpath, "source");
        assert_mapped(newpath, "hardat");
    } else {
        assert(strcmp(oldpath, "source") == 0 && strcmp(newpath, "local") == 0);
    }
    return 0;
}

// Simulate an older libc: absent symbols must return ENOSYS, never a raw syscall.
void *__wrap_dlsym(void *handle, const char *name) {
    if (strcmp(name, "copy_file_range") == 0 || strcmp(name, "memfd_create") == 0 ||
        strcmp(name, "getloadavg") == 0) return NULL;
    return __real_dlsym(handle, name);
}

int main(void) {
    assert(mkdir("/tmp/compat", 0700) == 0);
    int fd = open("/tmp/compat/source", O_CREAT | O_WRONLY | O_EXCL, 0600);
    assert(fd >= 0);
    assert(write(fd, "ok", 2) == 2);
    assert(close(fd) == 0);

    assert(link("/tmp/compat/source", "/tmp/compat/hard") == 0);
    assert(linkat(AT_FDCWD, "/tmp/compat/source", AT_FDCWD, "/tmp/compat/hardat", 0) == 0);
    assert(symlinkat("source", AT_FDCWD, "/tmp/compat/relative") == 0);
    assert(symlinkat("/tmp/compat/source", AT_FDCWD, "/tmp/compat/absolute") == 0);
    char buf[4096];
    assert(readlinkat(AT_FDCWD, "/tmp/compat/relative", buf, sizeof(buf)) == 6);
    assert(memcmp(buf, "source", 6) == 0);
    fd = open("/tmp/compat/absolute", O_RDONLY);
    assert(fd >= 0);
    assert(read(fd, buf, sizeof(buf)) == 2);
    assert(memcmp(buf, "ok", 2) == 0);
    assert(close(fd) == 0);

    int dirfd = open("/tmp/compat", O_RDONLY | O_DIRECTORY);
    assert(dirfd >= 0);
    assert(linkat(dirfd, "source", dirfd, "local", 0) == 0);
    assert(symlinkat("source", dirfd, "local-link") == 0);
    assert(readlinkat(dirfd, "local-link", buf, sizeof(buf)) == 6);
    assert(rename("/tmp/compat/source", "/tmp/compat/renamed") == 0);
    assert(renameat(dirfd, "renamed", dirfd, "source") == 0);
    assert(chdir("/tmp/compat") == 0);
    fd = openat(dirfd, "source", O_RDONLY);
    assert(fd >= 0);
    assert(close(fd) == 0);
    assert(close(dirfd) == 0);

#if !defined(__ANDROID_API__) || __ANDROID_API__ < 34
    errno = 0;
    assert(copy_file_range(-1, NULL, -1, NULL, 1, 0) == -1 && errno == ENOSYS);
#endif
#if !defined(__ANDROID_API__) || __ANDROID_API__ < 30
    errno = 0;
    assert(memfd_create("compat-test", 0) == -1 && errno == ENOSYS);
#endif
#if !defined(__ANDROID_API__) || __ANDROID_API__ < 29
    double load[1];
    errno = 0;
    assert(getloadavg(load, 1) == -1 && errno == ENOSYS);
#endif
    return 0;
}
