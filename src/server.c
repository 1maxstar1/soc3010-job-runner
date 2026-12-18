/* server.c - holds the job table, picks the next job, journals every change.
 *
 *   ./server <port>
 *
 * One thread per connection. The first line of a connection says who it is:
 * "HELLO <K>" is a worker and stays connected; anything else is one client
 * request, answered, and the connection is closed.
 *
 * Three rules hold everywhere in this file:
 *  1. Every job lives in the one table jobs[], guarded by the mutex lock.
 *  2. A job changes only through journal_line(): it writes the line to
 *     jobs.log, waits for the disk, and only then calls apply().
 *  3. apply() is the only code that changes a job, and it never writes
 *     to the journal. At start we replay jobs.log through apply() alone.
 *
 * Policy: priority with aging. The QUEUED job with the highest effective
 * priority runs first: its own priority (0..9) plus 1 for every AGE_STEP
 * seconds it has waited, at most 9. Equal effective priority: oldest first.
 */
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>

#include "common.h"
#include "journal.h"

#define JOURNAL     "jobs.log"
#define OUT_DIR     "out"
#define AGE_STEP    5        /* seconds of waiting worth one priority step */
#define MAX_WORKERS 64
#define CANCEL_WAIT 3        /* seconds a cancel waits for the worker's report */

enum state { QUEUED, RUNNING, DONE, KILLED_TIMEOUT, KILLED_SIGNAL, CANCELLED };

struct worker {
    int fd;
    int num;            /* worker 1, worker 2, ... in the log lines */
    int slots;          /* its K */
    int free;           /* slots not running a job now */
};

struct job {
    char id[32];        /* T6-7 */
    int timeout;        /* seconds */
    int prio;           /* 0..9, 9 is the highest */
    long submitted;     /* time() of the submit, for aging */
    char *cmd;
    enum state st;
    int code;           /* exit code for DONE, signal for KILLED_SIGNAL */
    struct worker *w;   /* the worker holding a slot for it, or NULL */
    int cancel_wanted;  /* a client asked to cancel it while RUNNING */
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;  /* a job finished */

static struct job **jobs;      /* jobs[n-1] is job T<team>-n */
static int njobs, jobs_cap;
static struct worker *workers[MAX_WORKERS];
static int worker_count;       /* workers ever connected, for their numbers */
static int jfd = -1;           /* the journal, open for appending */

static volatile sig_atomic_t stop;

/* ---------- the job table ------------------------------------------------ */

static const char *state_text(const struct job *j, char *buf, size_t size)
{
    switch (j->st) {
    case QUEUED:         snprintf(buf, size, "QUEUED"); break;
    case RUNNING:        snprintf(buf, size, "RUNNING"); break;
    case DONE:           snprintf(buf, size, "DONE %d", j->code); break;
    case KILLED_TIMEOUT: snprintf(buf, size, "KILLED TIMEOUT"); break;
    case KILLED_SIGNAL:  snprintf(buf, size, "KILLED SIGNAL %d", j->code); break;
    case CANCELLED:      snprintf(buf, size, "CANCELLED"); break;
    }
    return buf;
}

static int finished(const struct job *j)
{
    return j->st != QUEUED && j->st != RUNNING;
}

/* "T6-7" -> 7, or 0 if it is not one of our ids. */
static int id_number(const char *id)
{
    const char *prefix = "T" TEAM "-";
    size_t len = strlen(prefix);
    long n = 0;
    const char *p;

    if (strncmp(id, prefix, len) != 0 || id[len] == '\0' || id[len] == '0')
        return 0;
    for (p = id + len; *p != '\0'; p++) {
        if (*p < '0' || *p > '9' || n > 100000000)
            return 0;
        n = n * 10 + (*p - '0');
    }
    return (int)n;
}

static struct job *find_job(const char *id)
{
    int n = id_number(id);

    if (n < 1 || n > njobs)
        return NULL;
    return jobs[n - 1];
}

/* Change the table as one journal line says. Never writes the journal.
 * A line it does not understand is skipped. */
static void apply(const char *line)
{
    char id[32], word[16];
    int timeout, prio, off = 0, n, code;
    long when;
    struct job *j;

    if (sscanf(line, "SUBMIT %31s %d %d %ld %n", id, &timeout, &prio, &when, &off) == 4 &&
        off > 0) {
        n = id_number(id);
        if (n < 1)
            return;
        if (n > jobs_cap) {
            int cap = jobs_cap ? jobs_cap : 64;
            while (cap < n)
                cap *= 2;
            jobs = realloc(jobs, (size_t)cap * sizeof *jobs);
            if (jobs == NULL) {
                perror("realloc");
                exit(1);
            }
            memset(jobs + jobs_cap, 0, (size_t)(cap - jobs_cap) * sizeof *jobs);
            jobs_cap = cap;
        }
        if (jobs[n - 1] != NULL)              /* the same id twice: keep the first */
            return;
        j = calloc(1, sizeof *j);
        if (j == NULL || (j->cmd = strdup(line + off)) == NULL) {
            perror("calloc");
            exit(1);
        }
        snprintf(j->id, sizeof j->id, "%s", id);
        j->timeout = timeout;
        j->prio = prio;
        j->submitted = when;
        j->st = QUEUED;
        jobs[n - 1] = j;
        if (n > njobs)
            njobs = n;                         /* new ids continue after this one */
        return;
    }

    if (sscanf(line, "STATE %31s %15s", id, word) == 2 && (j = find_job(id)) != NULL) {
        const char *rest = strstr(line, word) + strlen(word);
        if (strcmp(word, "QUEUED") == 0)
            j->st = QUEUED;
        else if (strcmp(word, "RUNNING") == 0)
            j->st = RUNNING;
        else if (strcmp(word, "CANCELLED") == 0)
            j->st = CANCELLED;
        else if (strcmp(word, "DONE") == 0 && sscanf(rest, "%d", &code) == 1) {
            j->st = DONE;
            j->code = code;
        } else if (strcmp(word, "KILLED") == 0 && strstr(rest, "TIMEOUT") != NULL)
            j->st = KILLED_TIMEOUT;
        else if (strcmp(word, "KILLED") == 0 && sscanf(rest, " SIGNAL %d", &code) == 1) {
            j->st = KILLED_SIGNAL;
            j->code = code;
        }
    }
}

/* Rule 2: the line goes to the disk first, then the table changes.
 * Returns 0, or -1 when the journal refused the line: nothing changed. */
static int journal_line(const char *line)
{
    if (journal_append(jfd, line) != 0) {
        fprintf(stderr, "server: journal write failed: %s\n", strerror(errno));
        return -1;
    }
    apply(line);
    return 0;
}

/* The one function that changes the state of a job. Caller holds lock. */
static int set_state(struct job *j, const char *text)
{
    char line[JOURNAL_LINE];

    snprintf(line, sizeof line, "STATE %s %s", j->id, text);
    return journal_line(line);
}

/* ---------- the policy --------------------------------------------------- */

static int effective_prio(const struct job *j, long now)
{
    long p = j->prio + (now - j->submitted) / AGE_STEP;
    return p > 9 ? 9 : (int)p;
}

/* The next QUEUED job, or NULL. Caller holds lock. */
static struct job *pick_next(long now)
{
    struct job *best = NULL;
    int best_prio = -1, i;

    for (i = 0; i < njobs; i++) {
        struct job *j = jobs[i];
        int p;
        if (j == NULL || j->st != QUEUED)
            continue;
        p = effective_prio(j, now);
        if (p > best_prio) {           /* strictly higher: older wins ties */
            best = j;
            best_prio = p;
        }
    }
    return best;
}

static struct worker *free_worker(void)
{
    struct worker *best = NULL;
    int i;

    for (i = 0; i < MAX_WORKERS; i++)
        if (workers[i] != NULL && workers[i]->free > 0 &&
            (best == NULL || workers[i]->free > best->free))
            best = workers[i];
    return best;
}

/* While some worker has a free slot and a job waits: send it. Caller holds lock. */
static void dispatch(void)
{
    struct worker *w;
    struct job *j;
    long now = (long)time(NULL);
    int i, queued;

    while ((w = free_worker()) != NULL && (j = pick_next(now)) != NULL) {
        if (set_state(j, "RUNNING") != 0)
            return;
        j->w = w;
        w->free--;
        /* after the pick: j is RUNNING now, so it is not counted */
        queued = 0;
        for (i = 0; i < njobs; i++)
            if (jobs[i] != NULL && jobs[i]->st == QUEUED)
                queued++;
        printf("server: sent %s to worker %d (priority %d, waited %lds, effective %d, "
               "%d still queued)\n",
               j->id, w->num, j->prio, now - j->submitted, effective_prio(j, now), queued);
        /* If this fails the worker is gone; its thread sees the end of the
         * connection and puts the job back in the queue. */
        send_line(w->fd, "RUN %s %d %s", j->id, j->timeout, j->cmd);
    }
}

/* ---------- output files ------------------------------------------------- */

static void out_path(const struct job *j, char *buf, size_t size)
{
    snprintf(buf, size, OUT_DIR "/%s", j->id);
}

/* A new file's name lives in its directory: fsync the directory too, or after
 * a power cut the file itself may be missing. Returns 0, or -1. */
static int fsync_dir(const char *dir)
{
    int fd = open(dir, O_RDONLY), r;

    if (fd < 0)
        return -1;
    r = fsync(fd);
    close(fd);
    return r;
}

/* Written and on the disk, name included, before the job is journalled as
 * finished. */
static int save_output(const struct job *j, const char *data, size_t n)
{
    char path[64];
    int fd, r;

    out_path(j, path, sizeof path);
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return -1;
    r = write_all(fd, data, n);
    if (r == 0)
        r = fsync(fd);
    close(fd);
    if (r == 0)
        r = fsync_dir(OUT_DIR);              /* the name out/<id> is durable too */
    return r;
}

/* ---------- a worker connection ------------------------------------------ */

static void serve_worker(int fd, int k)
{
    char line[MAX_LINE], id[32], kind[16];
    struct worker *w;
    int i, slot = -1, num;
    unsigned long nbytes;

    if (k < 1 || k > 64) {
        send_line(fd, "ERR bad K");
        return;
    }
    w = calloc(1, sizeof *w);
    if (w == NULL)
        return;
    w->fd = fd;
    w->slots = w->free = k;

    pthread_mutex_lock(&lock);
    for (i = 0; i < MAX_WORKERS; i++)
        if (workers[i] == NULL) {
            slot = i;
            break;
        }
    if (slot < 0) {
        pthread_mutex_unlock(&lock);
        send_line(fd, "ERR too many workers");
        free(w);
        return;
    }
    workers[slot] = w;
    w->num = num = ++worker_count;
    printf("server: worker %d connected, K=%d\n", num, k);
    dispatch();
    pthread_mutex_unlock(&lock);

    /* RESULT <id> <DONE|TIMEOUT|CANCELLED|SIGNAL> <number> <nbytes>, then the bytes */
    while (recv_line(fd, line, sizeof line)) {
        char *data;
        int number;
        struct job *j;
        char text[48];

        if (sscanf(line, "RESULT %31s %15s %d %lu", id, kind, &number, &nbytes) != 4 ||
            nbytes > 2 * MAX_OUTPUT) {
            fprintf(stderr, "server: worker %d sent a bad line: %s\n", num, line);
            break;
        }
        data = malloc(nbytes + 1);
        if (data == NULL || read_exact(fd, data, nbytes) != 0) {
            free(data);
            break;
        }

        if (strcmp(kind, "DONE") == 0)
            snprintf(text, sizeof text, "DONE %d", number);
        else if (strcmp(kind, "TIMEOUT") == 0)
            snprintf(text, sizeof text, "KILLED TIMEOUT");
        else if (strcmp(kind, "CANCELLED") == 0)
            snprintf(text, sizeof text, "CANCELLED");
        else
            snprintf(text, sizeof text, "KILLED SIGNAL %d", number);

        pthread_mutex_lock(&lock);
        j = find_job(id);
        if (j != NULL && j->w == w) {
            j->w = NULL;
            w->free++;
            if (j->st == RUNNING) {
                if (save_output(j, data, nbytes) != 0)
                    fprintf(stderr, "server: cannot save the output of %s\n", j->id);
                if (set_state(j, text) == 0)
                    printf("server: %s finished on worker %d: %s\n", j->id, num, text);
            }
            pthread_cond_broadcast(&changed);
            dispatch();
        }
        pthread_mutex_unlock(&lock);
        free(data);
    }

    /* The worker is gone. Its running jobs go back to the queue. */
    pthread_mutex_lock(&lock);
    workers[slot] = NULL;
    printf("server: worker %d disconnected\n", num);
    for (i = 0; i < njobs; i++) {
        struct job *j = jobs[i];
        if (j == NULL || j->w != w)
            continue;
        j->w = NULL;
        if (j->st == RUNNING) {
            set_state(j, j->cancel_wanted ? "CANCELLED" : "QUEUED");
            printf("server: %s %s\n", j->id,
                   j->cancel_wanted ? "cancelled" : "back in the queue");
        }
    }
    pthread_cond_broadcast(&changed);
    dispatch();
    pthread_mutex_unlock(&lock);
    free(w);
}

/* ---------- one client request ------------------------------------------- */

static void do_submit(int fd, const char *line)
{
    char jl[JOURNAL_LINE], path[64];
    int timeout, prio, off = 0;
    const char *cmd;
    struct job *j;

    if (sscanf(line, "SUBMIT %d %d %n", &timeout, &prio, &off) != 2 || off == 0 ||
        timeout < 1 || prio < 0 || prio > 9) {
        send_line(fd, "ERR bad submit");
        return;
    }
    cmd = line + off;
    if (*cmd == '\0' || strlen(cmd) > MAX_CMD) {
        send_line(fd, "ERR bad command");
        return;
    }

    pthread_mutex_lock(&lock);
    snprintf(jl, sizeof jl, "SUBMIT T%s-%d %d %d %ld %s", TEAM, njobs + 1, timeout, prio,
             (long)time(NULL), cmd);
    if (journal_line(jl) != 0) {             /* not on the disk: no id */
        pthread_mutex_unlock(&lock);
        send_line(fd, "ERR journal");
        return;
    }
    j = jobs[njobs - 1];
    out_path(j, path, sizeof path);
    unlink(path);                            /* an old file from a deleted jobs.log */
    printf("server: accepted %s (timeout %d, priority %d): %s\n", j->id, timeout, prio, cmd);
    dispatch();
    pthread_mutex_unlock(&lock);
    send_line(fd, "ID %s", j->id);           /* rule 2: only now the answer */
}

static void do_status(int fd, const char *id)
{
    char text[48], reply[96];
    struct job *j;

    pthread_mutex_lock(&lock);
    j = find_job(id);
    if (j != NULL)
        snprintf(reply, sizeof reply, "STATE %s %s", j->id, state_text(j, text, sizeof text));
    else
        snprintf(reply, sizeof reply, "UNKNOWN %s", id);
    pthread_mutex_unlock(&lock);
    send_line(fd, "%s", reply);
}

static void do_cancel(int fd, const char *id)
{
    struct job *j;
    const char *answer;

    pthread_mutex_lock(&lock);
    j = find_job(id);
    if (j == NULL) {
        answer = "UNKNOWN";
    } else if (finished(j)) {
        answer = "FINISHED";
    } else if (j->st == QUEUED) {
        answer = set_state(j, "CANCELLED") == 0 ? "CANCELLED" : "ERR";
        printf("server: %s cancelled while queued\n", j->id);
    } else {
        /* RUNNING: only the worker can kill it. Ask, then wait for its report,
         * so that when we answer, nothing of the job is still running. */
        struct timespec until;

        j->cancel_wanted = 1;
        if (j->w != NULL)
            send_line(j->w->fd, "KILL %s", j->id);
        printf("server: cancel %s, asked worker %d\n", j->id, j->w ? j->w->num : 0);
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_sec += CANCEL_WAIT;
        while (j->st == RUNNING &&
               pthread_cond_timedwait(&changed, &lock, &until) == 0)
            ;
        if (j->st == RUNNING)                /* no report in time: cancel anyway */
            set_state(j, "CANCELLED");
        answer = j->st == CANCELLED ? "CANCELLED" : "FINISHED";
    }
    pthread_mutex_unlock(&lock);
    if (strcmp(answer, "ERR") == 0)
        send_line(fd, "ERR journal");
    else
        send_line(fd, "%s %s", answer, id);
}

static void do_fetch(int fd, const char *id)
{
    char path[64], buf[65536];
    struct job *j;
    struct stat sb;
    int out = -1, known, done;
    off_t left;

    pthread_mutex_lock(&lock);
    j = find_job(id);
    known = j != NULL;
    done = known && finished(j);
    if (done) {
        out_path(j, path, sizeof path);
        out = open(path, O_RDONLY);          /* the file never changes once finished */
    }
    pthread_mutex_unlock(&lock);

    if (!known) {
        send_line(fd, "UNKNOWN %s", id);
        return;
    }
    if (!done) {
        send_line(fd, "NOTDONE %s", id);
        return;
    }
    if (out < 0 || fstat(out, &sb) != 0) {   /* e.g. cancelled before it ran */
        if (out >= 0)
            close(out);
        send_line(fd, "OUTPUT %s 0", id);
        return;
    }
    left = sb.st_size;
    if (send_line(fd, "OUTPUT %s %lld", id, (long long)left) == 0) {
        while (left > 0) {
            ssize_t r = read(out, buf, left < (off_t)sizeof buf ? (size_t)left : sizeof buf);
            if (r <= 0 || write_all(fd, buf, (size_t)r) != 0)
                break;
            left -= r;
        }
    }
    close(out);
}

static void *serve(void *arg)
{
    int fd = *(int *)arg, k;
    char line[MAX_LINE], id[64];

    free(arg);
    if (!recv_line(fd, line, sizeof line)) {
        /* it closed, or died, before it sent one whole line: nothing happened */
        printf("server: client connected and left without a request\n");
    } else if (sscanf(line, "HELLO %d", &k) == 1) {
        serve_worker(fd, k);                 /* prints "worker N connected" */
    } else {
        printf("server: client connected: %.40s\n", line);
        if (strncmp(line, "SUBMIT ", 7) == 0)
            do_submit(fd, line);
        else if (sscanf(line, "STATUS %63s", id) == 1)
            do_status(fd, id);
        else if (sscanf(line, "CANCEL %63s", id) == 1)
            do_cancel(fd, id);
        else if (sscanf(line, "FETCH %63s", id) == 1)
            do_fetch(fd, id);
        else
            send_line(fd, "ERR unknown request");
    }
    close(fd);                               /* every connection we finish with */
    return NULL;
}

/* ---------- start, recovery, accept loop --------------------------------- */

static void on_term(int sig)
{
    (void)sig;
    stop = 1;
}

/* Replay jobs.log through apply() alone, then open it for appending and put
 * every job that was RUNNING when the old server died back in the queue. */
static void recover(int *jobs_found, int *requeued)
{
    char line[JOURNAL_LINE];
    int r = journal_read_open(JOURNAL), i;

    while (journal_next(r, line, sizeof line) == 1)
        apply(line);
    journal_read_close(r);

    jfd = journal_open(JOURNAL);
    if (jfd < 0) {
        perror("server: " JOURNAL);
        exit(1);
    }
    if (fsync_dir(".") != 0)                 /* a new jobs.log must survive a power cut */
        perror("server: fsync of the journal's directory");
    *jobs_found = *requeued = 0;
    for (i = 0; i < njobs; i++) {
        if (jobs[i] == NULL)
            continue;
        (*jobs_found)++;
        if (jobs[i]->st == RUNNING && set_state(jobs[i], "QUEUED") == 0)
            (*requeued)++;
    }
}

int main(int argc, char **argv)
{
    struct sigaction sa;
    sigset_t term, old;
    int port, lfd, found, requeued;
    pthread_attr_t attr;

    if (argc != 2 || (port = atoi(argv[1])) <= 0 || port > 65535) {
        fprintf(stderr, "usage: server <port>\n");
        return 4;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);        /* one event, one line, at once */
    signal(SIGPIPE, SIG_IGN);                /* a vanished peer must not kill us */

    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_term;                 /* no SA_RESTART: poll() wakes up */
    sigemptyset(&sa.sa_mask);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGINT, &sa, NULL);

    mkdir(OUT_DIR, 0755);
    recover(&found, &requeued);

    lfd = server_listen(port);               /* net.h, with SO_REUSEADDR */
    printf("server: listening on port %d\n", port);
    if (found > 0)
        printf("server: recovered %d jobs from %s, %d put back in the queue\n",
               found, JOURNAL, requeued);

    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    sigemptyset(&term);
    sigaddset(&term, SIGTERM);
    sigaddset(&term, SIGINT);

    while (!stop) {
        struct pollfd p = { lfd, POLLIN, 0 };
        int c, *arg;
        pthread_t t;

        if (poll(&p, 1, 500) <= 0)           /* timeout or signal: check stop */
            continue;
        c = accept(lfd, NULL, NULL);
        if (c < 0)
            continue;
        arg = malloc(sizeof *arg);
        if (arg == NULL) {
            close(c);
            continue;
        }
        *arg = c;
        /* Threads never see SIGTERM: only this loop does. */
        pthread_sigmask(SIG_BLOCK, &term, &old);
        if (pthread_create(&t, &attr, serve, arg) != 0) {
            close(c);
            free(arg);
        }
        pthread_sigmask(SIG_SETMASK, &old, NULL);
    }

    printf("server: SIGTERM, closing the listening socket and exiting\n");
    close(lfd);
    /* Every change is already on the disk: jobs.log needs nothing more. */
    return 0;
}
