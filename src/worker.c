/* worker.c - runs the jobs the server sends, on this machine.
 *
 *   ./worker <server-host> <server-port> [K]
 *
 * One process, one event loop (poll). It watches the server connection,
 * the output pipe of every running job, and a "self-pipe" that the signal
 * handlers write to, so that SIGCHLD and SIGTERM are handled in the loop and
 * not inside a handler.
 *
 * Every job runs in its own process group (setpgid), so kill(-pgid, ...)
 * reaches everything the job started: sh -c "sleep 100" is two processes.
 *
 * waitpid cannot tell a timeout from a cancel from any other kill, so the
 * worker writes down WHY it killed a job (reason) before it kills it.
 */
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>

#include "common.h"

#define MAX_JOBS 64

enum reason { NONE, TIMEOUT, CANCEL, SHUTDOWN };

struct wjob {
    int used;
    char id[32];
    pid_t pid;          /* the shell; also the process group id */
    int out;            /* read end of the output pipe, -1 at end of file */
    char *buf;          /* the captured output */
    size_t len, cap;
    long deadline;      /* milliseconds, monotonic clock */
    enum reason why;    /* set BEFORE we kill it */
    long kill_at;       /* timeout grace: SIGKILL the group at this time, 0 = none */
    int reaped, status;
};

#define GRACE_MS 1000   /* a timed-out job gets this long to clean up after SIGTERM */
#define CONNECT_WAIT 5  /* seconds we keep trying to reach the server at start */

static struct wjob jobs[MAX_JOBS];
static int server_fd = -1;
static int sig_pipe[2];     /* the signal handlers write one byte here */

static long now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void set_flags(int fd, int cloexec, int nonblock)
{
    if (cloexec)
        fcntl(fd, F_SETFD, fcntl(fd, F_GETFD) | FD_CLOEXEC);
    if (nonblock)
        fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
}

static void on_signal(int sig)
{
    char c = sig == SIGCHLD ? 'C' : 'T';
    int saved = errno;
    (void)!write(sig_pipe[1], &c, 1);
    errno = saved;
}

/* Like client_connect() in net.h, but it tries again every 100 ms for
 * CONNECT_WAIT seconds. "./server 5000 & ./worker 127.0.0.1 5000 &" starts both
 * in the same moment, and the server replays its journal before it listens:
 * a worker that gave up at the first refusal would lose that race. */
static int connect_to_server(const char *host, int port)
{
    char portstr[16];
    struct addrinfo hints, *res;
    int fd, tries;

    snprintf(portstr, sizeof portstr, "%d", port);
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host, portstr, &hints, &res) != 0) {
        fprintf(stderr, "worker: unknown host %s\n", host);
        exit(1);
    }
    for (tries = 0; tries < CONNECT_WAIT * 10; tries++) {
        fd = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
        if (fd >= 0 && connect(fd, res->ai_addr, res->ai_addrlen) == 0) {
            freeaddrinfo(res);
            return fd;
        }
        if (fd >= 0)
            close(fd);                   /* a failed socket is not reused */
        usleep(100000);
    }
    fprintf(stderr, "worker: cannot connect to %s:%d\n", host, port);
    exit(1);
}

/* ---------- starting a job ----------------------------------------------- */

/* The only place that calls fork. */
static void run_job(const char *id, int timeout, const char *cmd)
{
    struct wjob *j = NULL;
    int p[2], i, null;
    pid_t pid;

    for (i = 0; i < MAX_JOBS; i++)
        if (!jobs[i].used) {
            j = &jobs[i];
            break;
        }
    if (j == NULL || pipe(p) != 0) {
        /* No room: report it as failed rather than lose it. */
        send_line(server_fd, "RESULT %s DONE 127 0", id);
        return;
    }
    set_flags(p[0], 1, 1);
    set_flags(p[1], 1, 0);

    pid = fork();
    if (pid < 0) {
        close(p[0]);
        close(p[1]);
        send_line(server_fd, "RESULT %s DONE 127 0", id);
        return;
    }
    if (pid == 0) {
        /* child: a new process group, output into the pipe, then the shell */
        setpgid(0, 0);
        signal(SIGPIPE, SIG_DFL);
        signal(SIGTERM, SIG_DFL);
        signal(SIGCHLD, SIG_DFL);
        null = open("/dev/null", O_RDONLY);
        if (null >= 0) {
            dup2(null, STDIN_FILENO);
            close(null);
        }
        dup2(p[1], STDOUT_FILENO);       /* dup2 clears close-on-exec on 1 and 2 */
        dup2(p[1], STDERR_FILENO);       /* "ls /nonexistent" writes to stderr */
        /* every other descriptor (server socket, other pipes, p[0], p[1])
         * is close-on-exec and disappears at the exec */
        execl("/bin/sh", "sh", "-c", cmd, (char *)NULL);
        _exit(127);
    }

    setpgid(pid, pid);                   /* also here: no race with the child */
    close(p[1]);                         /* parent keeps only the read end */
    memset(j, 0, sizeof *j);
    j->used = 1;
    snprintf(j->id, sizeof j->id, "%s", id);
    j->pid = pid;
    j->out = p[0];
    j->deadline = now_ms() + (long)timeout * 1000;
    printf("worker: started %s (pid %d, timeout %ds): %s\n", id, (int)pid, timeout, cmd);
}

/* Timeout: SIGTERM first, so the job can clean up; the main loop sends
 * SIGKILL at kill_at if the job is still not over. Cancel and shutdown:
 * SIGKILL at once. */
static void kill_job(struct wjob *j, enum reason why)
{
    if (j->why == NONE)
        j->why = why;                    /* remember why, then kill */
    if (why == TIMEOUT) {
        kill(-j->pid, SIGTERM);          /* the whole process group */
        j->kill_at = now_ms() + GRACE_MS;
    } else {
        kill(-j->pid, SIGKILL);
        j->kill_at = 0;
    }
}

/* ---------- finishing a job ---------------------------------------------- */

static void read_output(struct wjob *j)
{
    char tmp[65536];

    while (j->out >= 0) {
        ssize_t r = read(j->out, tmp, sizeof tmp);
        if (r > 0) {
            size_t keep = (size_t)r;
            if (j->len + keep > MAX_OUTPUT)
                keep = MAX_OUTPUT - j->len;      /* we keep the first 16 MiB */
            if (j->len + keep > j->cap) {
                size_t cap = j->cap ? j->cap : 4096;
                char *nb;
                while (cap < j->len + keep)
                    cap *= 2;
                nb = realloc(j->buf, cap);
                if (nb == NULL)
                    keep = 0;
                else {
                    j->buf = nb;
                    j->cap = cap;
                }
            }
            memcpy(j->buf + j->len, tmp, keep);
            j->len += keep;
        } else if (r == 0) {
            close(j->out);               /* end of file: close our end */
            j->out = -1;
        } else {
            if (errno != EINTR)
                return;                  /* EAGAIN: nothing more for now */
        }
    }
}

/* The status we report: the reason we recorded comes before what waitpid says. */
static void report(struct wjob *j)
{
    char kind[16];
    int number = 0;

    if (j->why == TIMEOUT)
        snprintf(kind, sizeof kind, "TIMEOUT");
    else if (j->why == CANCEL)
        snprintf(kind, sizeof kind, "CANCELLED");
    else if (j->why == SHUTDOWN) {
        snprintf(kind, sizeof kind, "SIGNAL");
        number = SIGKILL;
    } else if (WIFEXITED(j->status)) {
        snprintf(kind, sizeof kind, "DONE");
        number = WEXITSTATUS(j->status);
    } else {
        snprintf(kind, sizeof kind, "SIGNAL"); /* killed by somebody else */
        number = WIFSIGNALED(j->status) ? WTERMSIG(j->status) : 0;
    }
    printf("worker: %s finished: %s %d, %zu bytes of output\n", j->id, kind, number, j->len);
    if (server_fd >= 0 &&
        (send_line(server_fd, "RESULT %s %s %d %zu", j->id, kind, number, j->len) != 0 ||
         write_all(server_fd, j->buf ? j->buf : "", j->len) != 0)) {
        close(server_fd);                /* best effort: the server is gone */
        server_fd = -1;
    }
    free(j->buf);
    memset(j, 0, sizeof *j);
    j->out = -1;
}

static void reap(void)
{
    pid_t pid;
    int status, i;

    while ((pid = waitpid(-1, &status, WNOHANG)) > 0)   /* reap every child: no zombies */
        for (i = 0; i < MAX_JOBS; i++)
            if (jobs[i].used && jobs[i].pid == pid) {
                jobs[i].reaped = 1;
                jobs[i].status = status;
            }
}

/* A job is over when the shell is reaped AND its pipe is at end of file. */
static void finish_ready(void)
{
    int i;
    for (i = 0; i < MAX_JOBS; i++)
        if (jobs[i].used && jobs[i].reaped && jobs[i].out < 0)
            report(&jobs[i]);
}

/* SIGTERM, or the server went away: kill every job, reap it, report it
 * (best effort, never a reason to hang), exit. */
static void shut_down(const char *why)
{
    int i;

    printf("worker: %s, killing %s jobs\n", why, "running");
    for (i = 0; i < MAX_JOBS; i++)
        /* kill_at: a timed-out job in its grace second; its shell may be
         * reaped already while the rest of its group still runs */
        if (jobs[i].used && (!jobs[i].reaped || jobs[i].kill_at))
            kill_job(&jobs[i], SHUTDOWN);
    for (i = 0; i < MAX_JOBS; i++) {
        struct wjob *j = &jobs[i];
        if (!j->used)
            continue;
        if (!j->reaped) {
            while (waitpid(j->pid, &j->status, 0) < 0 && errno == EINTR)
                ;
            j->reaped = 1;
        }
        read_output(j);                  /* what is already in the pipe */
        if (j->out >= 0) {
            close(j->out);
            j->out = -1;
        }
        report(j);
    }
    reap();                              /* anything else that is left */
    if (server_fd >= 0)
        close(server_fd);
    printf("worker: exiting\n");
    exit(0);
}

/* ---------- messages from the server ------------------------------------- */

static void handle_server_line(const char *line)
{
    char id[32];
    int timeout, off = 0, i;

    if (sscanf(line, "RUN %31s %d %n", id, &timeout, &off) == 2 && off > 0) {
        run_job(id, timeout, line + off);
    } else if (sscanf(line, "KILL %31s", id) == 1) {
        for (i = 0; i < MAX_JOBS; i++)
            if (jobs[i].used && strcmp(jobs[i].id, id) == 0 && !jobs[i].reaped) {
                printf("worker: cancel %s\n", id);
                kill_job(&jobs[i], CANCEL);
            }
    } else if (strncmp(line, "ERR", 3) == 0) {
        fprintf(stderr, "worker: server said: %s\n", line);
        exit(1);
    }
}

/* ---------- main loop ---------------------------------------------------- */

int main(int argc, char **argv)
{
    struct sigaction sa;
    int port, k = 1, i;

    if (argc < 3 || argc > 4 || (port = atoi(argv[2])) <= 0 ||
        (argc == 4 && ((k = atoi(argv[3])) < 1 || k > MAX_JOBS))) {
        fprintf(stderr, "usage: worker <server-host> <server-port> [K, 1..%d]\n", MAX_JOBS);
        return 4;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    signal(SIGPIPE, SIG_IGN);

    /* Connect first, install the handlers second: a SIGTERM while we are
     * still trying to connect just ends the worker, which has no jobs yet. */
    server_fd = connect_to_server(argv[1], port);
    set_flags(server_fd, 1, 0);

    if (pipe(sig_pipe) != 0) {
        perror("pipe");
        return 1;
    }
    set_flags(sig_pipe[0], 1, 1);
    set_flags(sig_pipe[1], 1, 1);
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal;
    sa.sa_flags = SA_RESTART | SA_NOCLDSTOP;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGCHLD, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);
    printf("worker: connected to %s:%d, K=%d\n", argv[1], port, k);
    if (send_line(server_fd, "HELLO %d", k) != 0) {
        fprintf(stderr, "worker: cannot talk to the server\n");
        return 1;
    }
    for (i = 0; i < MAX_JOBS; i++)
        jobs[i].out = -1;

    for (;;) {
        struct pollfd p[2 + MAX_JOBS];
        int map[2 + MAX_JOBS], n = 0, wait_ms = -1;
        long now = now_ms();

        if (server_fd < 0)                   /* a report failed: the server is gone */
            shut_down("lost the server");
        p[n].fd = sig_pipe[0];
        p[n].events = POLLIN;
        map[n++] = -1;
        p[n].fd = server_fd;
        p[n].events = POLLIN;
        map[n++] = -2;
        for (i = 0; i < MAX_JOBS; i++) {
            struct wjob *j = &jobs[i];
            if (!j->used)
                continue;
            if (j->out >= 0) {
                p[n].fd = j->out;
                p[n].events = POLLIN;
                map[n++] = i;
            }
            if (j->why == NONE || j->kill_at) {  /* sleep no longer than the next deadline */
                long left = (j->why == NONE ? j->deadline : j->kill_at) - now;
                if (left < 0)
                    left = 0;
                if (wait_ms < 0 || left < wait_ms)
                    wait_ms = (int)left;
            }
        }

        for (i = 0; i < n; i++)
            p[i].revents = 0;
        if (poll(p, (nfds_t)n, wait_ms) < 0) {
            /* Interrupted by a signal: revents says nothing, so poll again.
             * The handler wrote to the self-pipe, which wakes the next poll. */
            if (errno == EINTR)
                continue;
            perror("poll");
            shut_down("poll failed");
        }

        if (p[0].revents & POLLIN) {
            char c;
            int term = 0;
            while (read(sig_pipe[0], &c, 1) == 1)
                if (c == 'T')
                    term = 1;
            reap();
            if (term)
                shut_down("SIGTERM");
        }
        for (i = 2; i < n; i++)
            if (p[i].revents & (POLLIN | POLLHUP | POLLERR))
                read_output(&jobs[map[i]]);

        /* timeouts */
        now = now_ms();
        for (i = 0; i < MAX_JOBS; i++)
            if (jobs[i].used && jobs[i].why == NONE && now >= jobs[i].deadline) {
                printf("worker: %s ran out of time, killing it\n", jobs[i].id);
                kill_job(&jobs[i], TIMEOUT);
            } else if (jobs[i].used && jobs[i].kill_at && now >= jobs[i].kill_at) {
                printf("worker: %s still running after SIGTERM, sending SIGKILL\n", jobs[i].id);
                kill(-jobs[i].pid, SIGKILL);
                jobs[i].kill_at = 0;
            }

        if (p[1].revents & (POLLIN | POLLHUP | POLLERR)) {
            char line[MAX_LINE];
            if (!recv_line(server_fd, line, sizeof line)) {
                close(server_fd);
                server_fd = -1;
                shut_down("the server closed the connection");
            }
            handle_server_line(line);
        }

        reap();
        finish_ready();
    }
}
