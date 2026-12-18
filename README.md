# Distributed Job Runner

SOC 3010 Operating Systems, Inha University in Tashkent, term project.

Team number: 6  
Team leader: Ayubkhon Anvarov (U2010034)

A small job runner in C for Ubuntu Linux. You submit a shell command from one
machine and it runs on another. The server keeps track of every job, kills a job
that runs past its time limit, keeps its output, and does not lose an accepted job
even if it is killed with `kill -9`.

| Program | What it does |
|---|---|
| `client` | Sends one request (`submit`, `status`, `cancel` or `fetch`), prints the answer and exits. |
| `server` | Serves many clients at once, one thread per connection. It holds the job table, writes the journal `jobs.log`, and picks which job runs next and on which worker. |
| `worker` | Runs on a second machine and connects to the server. It runs each job as `/bin/sh -c "<command>"` in its own process group, reads stdout and stderr through a pipe, kills the job on timeout, and reports the real exit status. |

## Components and owners

| Component | Owner | Files |
|---|---|---|
| Protocol and client | Otabek Ibragimov (U2310094) | `src/client.c`, `src/common.h`, `docs/protocol.md` |
| Scheduler and policy | Ruslanbek Bozorov (U2310063) | `src/server.c`: `pick_next`, `effective_prio`, `dispatch` |
| Worker and limits | Denis Tagayev (U2310263) | `src/worker.c` |
| Durability and recovery | Abdulbosit Yo'ldoshev (U2310293) | `src/server.c`: `apply`, `journal_line`, `set_state`, `recover`, `serve_worker` (disconnect), `do_cancel` |
| Operations, report, testing and load | Ayubkhon Anvarov (U2010034) | `Makefile`, `tests/check.sh`, `.github/workflows/check.yml`, `report.pdf` |

## Build and run

```bash
make                 # builds server, worker and client in the root
make clean           # deletes them
```

On the server machine (`ip a` shows its address):

```bash
./server 5000
```

On the worker machine:

```bash
./worker 192.168.1.23 5000 2
```

From any machine:

```bash
./client 192.168.1.23 5000 submit "sort big.txt" 30 5
./client 192.168.1.23 5000 status T6-1
./client 192.168.1.23 5000 fetch T6-1
./client 192.168.1.23 5000 cancel T6-1
```

## Scheduling policy: priority with aging

The QUEUED job with the highest effective priority runs first. Effective priority is
the job's own priority (0 to 9, 9 highest, default 0) plus 1 for every 5 seconds it
has waited, up to 9. On a tie the older job runs first, so if nobody sets a priority
the policy is plain FIFO. Each time the server sends a job to a worker it prints the
priority, the wait and the effective priority; the report's trace comes from those lines.

## Durability

Every change to a job goes through one function. It appends a line to `jobs.log`
with `journal_append`, which calls `fsync`, and only then changes the table and
answers the client. A job's output goes to `out/<id>` and is synced to disk before
the job is marked finished in the journal. On start the server replays `jobs.log`,
puts every job that was RUNNING back in the queue, and numbers new jobs after the
last id it found.

## Example: an accounting day

`examples/accounting/` runs the job runner on a small bookkeeping day: postings,
a balance, a month-end report, and a `kill -9` that shows why a payment job must
not run twice. Start it with `bash examples/accounting/demo.sh`.

## Tests

```bash
bash tests/check.sh          # rows 1 to 13 of the specification, on 127.0.0.1:5000
PORT=5050 bash tests/check.sh
```

GitHub Actions runs the same script on clean Ubuntu 22.04 and 24.04 machines after
every push.

`src/journal.h` is the course's file and `src/net.h` is the course's file from
Homework 2. Neither has been changed.
