# The protocol on one page

Everything goes over TCP. Clients connect to the server, and so do workers, which
means the server does not need a list of workers. Every message is one line ending
in `\n`, and it is read in a loop because one `write` does not always arrive as one
`read`. The only raw bytes on the wire are job output, and a line giving their
length always comes first.

The first line of a connection says who is talking. `HELLO` means a worker, which
stays connected. Anything else is a client: it sends one request, reads one answer,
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

How the answer to fetch ends: with a length prefix. Output can contain any bytes
and may not end in a newline, so the server first sends its size in
`OUTPUT <id> <n>`, and the client reads exactly `n` bytes after that line.

The client turns each answer into the line and exit code the contract asks for:
`ID` prints the id, exit 0; `STATE` prints `<id> <state>`, exit 0; `FINISHED`
prints `<id> ALREADY FINISHED`, exit 1; `NOTDONE` prints `<id> NOT FINISHED` on
stderr, exit 1; `UNKNOWN` prints `<id> UNKNOWN`, exit 2.

The client waits up to 10 seconds for the server to say anything. The longest the
server ever waits on purpose is 3 s, when it cancels a running job. After 10 s the
client prints `client: no answer from <host>:<port>` on stderr and exits with 4.

## Worker ↔ server

| Message | Sent by | Fields | Meaning |
|---|---|---|---|
| `HELLO <K>` | worker, first | K = slots | "I run at most K jobs at once" |
| `RUN <id> <timeout> <command>` | server | | start this job now |
| `KILL <id>` | server | | a client cancelled it: kill it and report |
| `RESULT <id> <kind> <number> <n>` + `n` bytes | worker | kind: `DONE` (number = exit code), `TIMEOUT`, `CANCELLED`, `SIGNAL` (number = signal) | the job is over; the bytes are its output (stdout and stderr) |
| `ERR <reason>` | server | | refused (bad K, too many workers) |

A worker answers every `RUN` with exactly one `RESULT`. When a worker's connection
ends, the server puts that worker's RUNNING jobs back in the queue.

## The journal (`jobs.log`)

There are two kinds of line. The server writes the line before it changes the
table and before it answers anyone:

```
SUBMIT <id> <timeout> <prio> <submit time, seconds since 1970> <command>
STATE <id> <state>
```
