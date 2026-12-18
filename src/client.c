/* client.c - one request, one answer, exit.
 *
 *   ./client <host> <port> submit "<command>" <timeout> [priority]
 *   ./client <host> <port> status <id>
 *   ./client <host> <port> cancel <id>
 *   ./client <host> <port> fetch  <id>
 *
 * Exit codes: 0 ok, 1 "already finished" / "not finished",
 *             2 unknown id, 3 cannot connect, 4 bad usage, server error,
 *             or no answer within ANSWER_TIMEOUT seconds.
 */
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>

#include "common.h"

/* The longest the server waits on purpose before it answers is 3 s, when it
 * cancels a running job (CANCEL_WAIT). A server that says nothing for 10 s is
 * stuck, or is not our server. */
#define ANSWER_TIMEOUT 10

static void usage(void)
{
    fprintf(stderr,
            "usage: client <host> <port> submit \"<command>\" <timeout> [priority]\n"
            "       client <host> <port> status|cancel|fetch <id>\n");
    exit(4);
}

/* Like client_connect() in net.h, but a failure prints the line the
 * contract asks for and exits with 3, where net.h would exit with 1. */
static int connect_or_exit(const char *host, const char *port)
{
    struct addrinfo hints, *res, *a;
    int fd = -1;

    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, port, &hints, &res) == 0) {
        for (a = res; a != NULL; a = a->ai_next) {
            fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
            if (fd < 0)
                continue;
            if (connect(fd, a->ai_addr, a->ai_addrlen) == 0)
                break;
            close(fd);
            fd = -1;
        }
        freeaddrinfo(res);
    }
    if (fd < 0) {
        fprintf(stderr, "client: cannot connect to %s:%s\n", host, port);
        exit(3);
    }
    return fd;
}

/* Parse a whole decimal number in [lo, hi]. Returns 0 on success. */
static int parse_int(const char *s, long lo, long hi, long *out)
{
    char *end;
    long v;

    errno = 0;
    v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < lo || v > hi)
        return -1;
    *out = v;
    return 0;
}

/* The answer to fetch: "OUTPUT <id> <n>" and then exactly n raw bytes. */
static int print_output(int fd, const char *answer)
{
    char id[64], buf[65536];
    unsigned long left;

    if (sscanf(answer, "OUTPUT %63s %lu", id, &left) != 2)
        return -1;
    while (left > 0) {
        size_t chunk = left < sizeof buf ? left : sizeof buf;
        if (read_exact(fd, buf, chunk) != 0 ||
            write_all(STDOUT_FILENO, buf, chunk) != 0)
            return -1;
        left -= chunk;
    }
    return 0;
}

int main(int argc, char **argv)
{
    char answer[MAX_LINE], word[32];
    const char *verb, *id;
    long timeout, prio = 0;
    int fd;

    signal(SIGPIPE, SIG_IGN);   /* a dead server gives an error, not a death */
    if (argc < 5)
        usage();
    verb = argv[3];

    /* Check the arguments before we connect. */
    if (strcmp(verb, "submit") == 0) {
        if (argc < 6 || argc > 7 ||
            parse_int(argv[5], 1, 1000000, &timeout) != 0 ||
            (argc == 7 && parse_int(argv[6], 0, 9, &prio) != 0))
            usage();
        if (argv[4][0] == '\0' || strlen(argv[4]) > MAX_CMD ||
            strchr(argv[4], '\n') != NULL) {
            fprintf(stderr, "client: the command must be one line of at most %d bytes\n",
                    MAX_CMD);
            exit(4);
        }
    } else if (strcmp(verb, "status") != 0 && strcmp(verb, "cancel") != 0 &&
               strcmp(verb, "fetch") != 0) {
        usage();
    } else if (argc != 5 || strlen(argv[4]) > 60 || strchr(argv[4], ' ') != NULL) {
        usage();
    }

    fd = connect_or_exit(argv[1], argv[2]);
    {
        /* every read on fd now gives up after ANSWER_TIMEOUT seconds and
         * fails with errno EAGAIN (EWOULDBLOCK), instead of waiting forever */
        struct timeval tv = { ANSWER_TIMEOUT, 0 };
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    }

    if (strcmp(verb, "submit") == 0) {
        if (send_line(fd, "SUBMIT %ld %ld %s", timeout, prio, argv[4]) != 0)
            goto lost;
    } else {
        /* STATUS, CANCEL or FETCH, then the id */
        size_t i;
        for (i = 0; verb[i] != '\0' && i < sizeof word - 1; i++)
            word[i] = (char)(verb[i] - 'a' + 'A');
        word[i] = '\0';
        if (send_line(fd, "%s %s", word, argv[4]) != 0)
            goto lost;
    }

    /* recv_line returns 0 both when the server closes the connection (read
     * gives 0, errno untouched) and when the time runs out (read gives -1,
     * errno EAGAIN). errno = 0 first, so that "lost:" can tell them apart. */
    errno = 0;
    if (!recv_line(fd, answer, sizeof answer))
        goto lost;
    id = argv[4];

    /* Turn the server's answer into the line and the exit code of the contract. */
    if (strncmp(answer, "ID ", 3) == 0) {
        printf("%s\n", answer + 3);
        close(fd);
        return 0;
    }
    if (strncmp(answer, "STATE ", 6) == 0) {          /* STATE T6-7 DONE 0 */
        printf("%s\n", answer + 6);
        close(fd);
        return 0;
    }
    if (strncmp(answer, "CANCELLED ", 10) == 0) {
        printf("%s CANCELLED\n", id);
        close(fd);
        return 0;
    }
    if (strncmp(answer, "FINISHED ", 9) == 0) {
        printf("%s ALREADY FINISHED\n", id);
        close(fd);
        return 1;
    }
    if (strncmp(answer, "OUTPUT ", 7) == 0) {
        int r = print_output(fd, answer);
        close(fd);
        if (r != 0)
            goto lost;
        return 0;
    }
    if (strncmp(answer, "NOTDONE ", 8) == 0) {
        fprintf(stderr, "%s NOT FINISHED\n", id);
        close(fd);
        return 1;
    }
    if (strncmp(answer, "UNKNOWN ", 8) == 0) {
        printf("%s UNKNOWN\n", id);
        close(fd);
        return 2;
    }
    fprintf(stderr, "client: server said: %s\n", answer);
    close(fd);
    return 4;

lost:
    if (errno == EAGAIN || errno == EWOULDBLOCK)
        fprintf(stderr, "client: no answer from %s:%s\n", argv[1], argv[2]);
    else
        fprintf(stderr, "client: the server closed the connection\n");
    close(fd);
    return 4;
}
