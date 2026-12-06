/**
 * @file src/libc/stdio.c
 * @brief POSIX stdio over file descriptors
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>

struct __sFILE {
    int fd;
    int eof;
    int err;
    int ungot;
};

static FILE gStdin  = { STDIN_FILENO, 0, 0, -1 };
static FILE gStdout = { STDOUT_FILENO, 0, 0, -1 };
static FILE gStderr = { STDERR_FILENO, 0, 0, -1 };

FILE *stdin  = &gStdin;
FILE *stdout = &gStdout;
FILE *stderr = &gStderr;

size_t fwrite(const void *ptr, size_t size, size_t nmemb, FILE *stream)
{
    const char *p = (const char*)ptr;
    size_t total = size * nmemb;
    size_t done = 0;

    if (!stream || !total) return 0;
    while (done < total) {
        ssize_t n = write(stream->fd, p + done, total - done);
        if (n <= 0) { stream->err = 1; break; }
        done += (size_t)n;
    }
    return size ? done / size : 0;
}

size_t fread(void *ptr, size_t size, size_t nmemb, FILE *stream)
{
    char *p = (char*)ptr;
    size_t total = size * nmemb;
    size_t done = 0;

    if (!stream || !total) return 0;
    while (done < total) {
        ssize_t n = read(stream->fd, p + done, total - done);
        if (n <= 0) { if (n == 0) stream->eof = 1; else stream->err = 1; break; }
        done += (size_t)n;
    }
    return size ? done / size : 0;
}

int vfprintf(FILE *stream, const char *fmt, va_list ap)
{
    char stackbuf[512];
    va_list copy;
    int n;

    va_copy(copy, ap);
    n = vsnprintf(stackbuf, sizeof(stackbuf), fmt, ap);
    if (n < 0) return n;
    if ((size_t)n < sizeof(stackbuf)) {
        fwrite(stackbuf, 1, (size_t)n, stream);
        va_end(copy);
        return n;
    }
    {
        char *buf = (char*)malloc((size_t)n + 1);
        if (!buf) { errno = ENOMEM; return -1; }
        vsnprintf(buf, (size_t)n + 1, fmt, copy);
        fwrite(buf, 1, (size_t)n, stream);
        free(buf);
    }
    va_end(copy);
    return n;
}

int fprintf(FILE *stream, const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vfprintf(stream, fmt, ap);
    va_end(ap);
    return n;
}

int printf(const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vfprintf(stdout, fmt, ap);
    va_end(ap);
    return n;
}

int vprintf(const char *fmt, va_list ap)
{
    return vfprintf(stdout, fmt, ap);
}

int putchar(int c)
{
    char ch = (char)c;
    return fwrite(&ch, 1, 1, stdout) == 1 ? (unsigned char)ch : EOF;
}

int puts(const char *s)
{
    if (fwrite(s, 1, strlen(s), stdout) < strlen(s)) return EOF;
    if (fwrite("\n", 1, 1, stdout) != 1) return EOF;
    return 0;
}

int getchar(void)
{
    char ch;
    return fread(&ch, 1, 1, stdin) == 1 ? (unsigned char)ch : EOF;
}

int fputc(int c, FILE *stream)
{
    char ch = (char)c;
    return fwrite(&ch, 1, 1, stream) == 1 ? (unsigned char)ch : EOF;
}

int fgetc(FILE *stream)
{
    char ch;
    if (stream && stream->ungot >= 0) {
        int c = stream->ungot;
        stream->ungot = -1;
        return c;
    }
    return fread(&ch, 1, 1, stream) == 1 ? (unsigned char)ch : EOF;
}

FILE *fopen(const char *path, const char *mode)
{
    int flags, fd;
    FILE *f;

    if (!path || !mode) { errno = EINVAL; return 0; }
    switch (mode[0]) {
    case 'r': flags = (mode[1] == '+') ? O_RDWR : O_RDONLY; break;
    case 'w': flags = (mode[1] == '+') ? (O_RDWR | O_CREAT | O_TRUNC)
                                        : (O_WRONLY | O_CREAT | O_TRUNC); break;
    case 'a': flags = (mode[1] == '+') ? (O_RDWR | O_CREAT | O_APPEND)
                                        : (O_WRONLY | O_CREAT | O_APPEND); break;
    default: errno = EINVAL; return 0;
    }

    fd = open(path, flags, 0644);
    if (fd < 0) return 0;
    f = (FILE*)malloc(sizeof(FILE));
    if (!f) { close(fd); errno = ENOMEM; return 0; }
    f->fd = fd;
    f->eof = f->err = 0;
    f->ungot = -1;
    return f;
}

int fclose(FILE *stream)
{
    int r;
    if (!stream) return EOF;
    r = close(stream->fd);
    if (stream != stdin && stream != stdout && stream != stderr)
        free(stream);
    return r == 0 ? 0 : EOF;
}

int fflush(FILE *stream)
{
    (void)stream;
    return 0;
}

int fileno(FILE *stream)
{
    return stream ? stream->fd : -1;
}
