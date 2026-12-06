/**
 * @file src/include/unistd.h
 * @brief unistd module for SexyOS.
 */
#ifndef SEXYOS_UNISTD_H
#define SEXYOS_UNISTD_H

#include <sys/types.h>

ssize_t read(int fd, void *buf, size_t count);
ssize_t write(int fd, const void *buf, size_t count);
int     close(int fd);
off_t   lseek(int fd, off_t offset, int whence);
int     open(const char *path, int flags, ...);

pid_t   getpid(void);
void    _exit(int status);
unsigned int sleep(unsigned int seconds);

#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2

#define STDIN_FILENO  0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2

#endif
