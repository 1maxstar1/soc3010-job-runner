# The protocol on one page

Transport: TCP. Clients connect to the server; workers connect to the server too
(the server needs no list of workers). Every message is **one line ending in `\n`**,
read in a loop, because one `write` is not one `read`. The only raw bytes on the
wire are job output, and they always follow a line that gives their length.

The first line of a connection says who is talking: `HELLO` is a worker and stays
connected; anything else is a client, which sends one request, reads one answer,
and the connection is closed.

## Client → server

| Message | Fields | Answer |
|---|---|---|
| `SUBMIT <timeout> <prio> <command>` | timeout in whole seconds ≥ 1, priority 0–9, the rest of the line is the command | `ID <id>` once the job is in `jobs.log`, or `ERR <reason>` |
| `STATUS <id>` | job id | `STATE <id> <state>`, or `UNKNOWN <id>` |
| `CANCEL <id>` | job id | `CANCELLED <id>`, `FINISHED <id>`, or `UNKNOWN <id>` |
| `FETCH <id>` | job id | `OUTPUT <id> <n>` followed by exactly `n` bytes, `NOTDONE <id>`, or `UNKNOWN <id>` |

`<state>` is one of `QUEUED`, `RUNNING`, `DONE <exit code>`, `KILLED TIMEOUT`,
`KILLED SIGNAL <n>`, `CANCELLED`.

**How the answer to fetch ends:** with a length prefix. The output may contain any
bytes and need not end in a newline, so the server first sends its size in
`OUTPUT <id> <n>`, and the client reads exactly `n` bytes after that line.

The client turns the answer into the contract's line and exit code: `ID` → the id,
exit 0; `STATE` → `<id> <state>`, exit 0; `FINISHED` → `<id> ALREADY FINISHED`,
exit 1; `NOTDONE` → `<id> NOT FINISHED` on stderr, exit 1; `UNKNOWN` →
`<id> UNKNOWN`, exit 2.

The client waits at most 10 seconds for the server to send anything (the longest
the server rightly waits is a cancel, 3 s); after that it prints
`client: no answer from <host>:<port>` on stderr and exits with 4.

## Worker ↔ server

| Message | Sent by | Fields | Meaning |
|---|---|---|---|
| `HELLO <K>` | worker, first | K = slots | "I run at most K jobs at once" |
| `RUN <id> <timeout> <command>` | server | | start this job now |
| `KILL <id>` | server | | a client cancelled it: kill it and report |
| `RESULT <id> <kind> <number> <n>` + `n` bytes | worker | kind: `DONE` (number = exit code), `TIMEOUT`, `CANCELLED`, `SIGNAL` (number = signal) | the job is over; the bytes are its output (stdout and stderr) |
| `ERR <reason>` | server | | refused (bad K, too many workers) |

A worker answers every `RUN` with exactly one `RESULT`. When a worker's connection
ends, the server puts its RUNNING jobs back in the queue.

## The journal (`jobs.log`)

Two kinds of line, written by the server **before** it changes the table and
before it answers:

```
SUBMIT <id> <timeout> <prio> <submit time, seconds since 1970> <command>
STATE <id> <state>
```
