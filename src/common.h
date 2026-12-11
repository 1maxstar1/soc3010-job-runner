/* common.h - what the server, the worker and the client share.
 *
 * The wire format is described in docs/protocol.md. Every message is one
 * line ending in '\n'. The only raw bytes on the wire are job output:
 * they follow a line that gives their length (RESULT and OUTPUT).
 */
#ifndef COMMON_H
#define COMMON_H

#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "net.h"

/* Our team number: every job id is T<TEAM>-<n>, e.g. T12-7.
 * Change it here, or build with: make TEAM=12 */
#ifndef TEAM
#define TEAM "00"
#endif

#define MAX_LINE   4096          /* longest protocol line, '\n' included */
#define MAX_CMD    3800          /* longest command: it must fit in a journal line */
#define MAX_OUTPUT (16u << 20)   /* we keep at most 16 MiB of output per job */

/* Write all n bytes, even if the kernel takes them in pieces.
 * Returns 0, or -1 if the other side is gone. */
static inline int write_all(int fd, const void *buf, size_t n)
{
    const char *p = buf;

    while (n > 0) {
        ssize_t w = write(fd, p, n);
        if (w < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        p += w;
        n -= (size_t)w;
    }
    return 0;
}

/* Read exactly n bytes: one read is not one write.
 * Returns 0, or -1 if the connection ended first. */
static inline int read_exact(int fd, void *buf, size_t n)
{
    char *p = buf;

    while (n > 0) {
        ssize_t r = read(fd, p, n);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            return -1;
        p += r;
        n -= (size_t)r;
    }
    return 0;
}

/* Send one message: printf-style, '\n' added. Returns 0 or -1. */
static inline int send_line(int fd, const char *fmt, ...)
    __attribute__((format(printf, 2, 3)));

static inline int send_line(int fd, const char *fmt, ...)
{
    char buf[MAX_LINE];
    va_list ap;
    int n;

    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof buf - 1, fmt, ap);
    va_end(ap);
    if (n < 0 || n >= (int)sizeof buf - 1)
        return -1;
    buf[n++] = '\n';
    return write_all(fd, buf, (size_t)n);
}

/* Read one message into buf, without its '\n'.
 * Returns 1 with a line, 0 if the connection ended (or the line was torn). */
static inline int recv_line(int fd, char *buf, int size)
{
    int n = 0;
    char c;

    for (;;) {
        ssize_t r = read(fd, &c, 1);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            return 0;
        if (c == '\n')
            break;
        if (n < size - 1)
            buf[n++] = c;
    }
    buf[n] = '\0';
    return 1;
}

#endif
