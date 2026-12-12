# Distributed Job Runner

SOC 3010 Operating Systems, Inha University in Tashkent: term project.

**Team number:** TODO  
**Team leader:** Ayubkhon Anvarov (U2010034)

A small distributed job runner in C for Ubuntu Linux. A user submits a shell
command from one machine and it runs on another. The system tracks every job,
enforces its time limit, returns its output, and loses no accepted job even if the
server is killed with `kill -9`.

| Program | What it does |
|---|---|
| `client` | One request, one answer, exit: `submit`, `status`, `cancel`, `fetch`. |
| `server` | Accepts many clients at once (one thread per connection), keeps the job table and the journal `jobs.log`, and decides which job runs next on which worker. |
| `worker` | Runs on a second machine, connects to the server, runs each job as `/bin/sh -c "<command>"` in its own process group, captures stdout and stderr through a pipe, kills it on timeout, and reports the real exit status. |

## Components and owners

| Component | Owner | Files |
|---|---|---|
| Protocol and client | Otabek Ibragimov (U2310094) | `src/client.c`, `src/common.h`, `docs/protocol.md` |
| Scheduler and policy | Ruslanbek Bozorov (U2310063) | `src/server.c`: `pick_next`, `effective_prio`, `dispatch` |
| Worker and limits | Denis Tagayev (U2310263) | `src/worker.c` |
| Durability and recovery | Abdulbosit Yo'ldoshev (U2310293) | `src/server.c`: `apply`, `journal_line`, `set_state`, `recover`, `serve_worker` (disconnect), `do_cancel` |
| Operations and report (and testing and load) | Ayubkhon Anvarov (U2010034) | `Makefile`, `tests/check.sh`, `.github/workflows/check.yml`, `report.pdf` |

## Build and run

```bash
make                 # server, worker, client in the root
make TEAM=12         # job ids T12-1, T12-2, ... (or set TEAM in src/common.h)
```

On the server machine (find its address with `ip a`):

```bash
./server 5000
```

On the worker machine:

```bash
./worker 192.168.1.23 5000 2
```

Anywhere:

```bash
./client 192.168.1.23 5000 submit "sort big.txt" 30 5
./client 192.168.1.23 5000 status T12-1
./client 192.168.1.23 5000 fetch T12-1
./client 192.168.1.23 5000 cancel T12-1
```

## Scheduling policy: priority with aging

The QUEUED job with the highest effective priority runs first. Effective priority is
the job's own priority (0–9, 9 highest, default 0) plus 1 for every 5 seconds it has
waited, at most 9. Ties go to the oldest job, so with no priorities the policy is
FIFO. The server prints every dispatch with the priority, the wait and the effective
priority, which is the trace for the report.

## Durability

Every change goes through one function that appends a line to `jobs.log` with
`journal_append` (which calls `fsync`) **before** the table changes and before the
client gets an answer. Output is written to `out/<id>` and synced before the job is
journalled as finished. At start the server replays `jobs.log`, puts every job that
was RUNNING back in the queue, and continues the ids after the last one.

## Tests

```bash
bash tests/check.sh          # rows 1 to 13 of the specification, on 127.0.0.1:5000
PORT=5050 bash tests/check.sh
```

GitHub Actions runs the same script on fresh Ubuntu 22.04 and 24.04 on every push.

`src/journal.h` is the course's file, unchanged. `src/net.h` is the course's file
from Homework 2, unchanged.
