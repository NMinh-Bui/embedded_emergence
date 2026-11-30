/* No filesystem: UART output uses HAL explicitly, printf formatting uses memory. */
#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <stddef.h>

extern char _heap_start, _heap_end;

void *_sbrk(ptrdiff_t increment) {
    static char *current;
    if (!current) {
        current = &_heap_start;
    }
    if (increment < 0 || increment > &_heap_end - current) {
        errno = ENOMEM;
        return (void *)-1;
    }
    char *old = current;
    current += increment;
    return old;
}

int _close(int fd) {
    (void)fd;
    errno = EBADF;
    return -1;
}

int _fstat(int fd, struct stat *st) {
    (void)fd;
    st->st_mode = S_IFCHR;
    return 0;
}

int _isatty(int fd) {
    (void)fd;
    return 1;
}

int _lseek(int fd, int offset, int whence) {
    (void)fd;
    (void)offset;
    (void)whence;
    errno = ESPIPE;
    return -1;
}

int _read(int fd, char *buffer, int length) {
    (void)fd;
    (void)buffer;
    (void)length;
    errno = ENOSYS;
    return -1;
}

int _write(int fd, const char *buffer, int length) {
    (void)fd;
    (void)buffer;
    (void)length;
    errno = ENOSYS;
    return -1;
}

int _getpid(void) {
    return 1;
}

int _kill(int pid, int signal) {
    (void)pid;
    (void)signal;
    errno = EINVAL;
    return -1;
}

void _exit(int status) {
    (void)status;
    while (1) {
    }
}
