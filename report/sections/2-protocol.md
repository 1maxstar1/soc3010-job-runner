## 2. The protocol

Everything runs over TCP, and every message is one line ending in `\n`. TCP is a
stream: one `write` can arrive in several `read`s, and two `write`s can arrive in one.
So `recv_line` reads until it sees `\n`, and `write_all` and `read_exact` loop until
every byte has gone through. The first line of a connection says who is talking. `HELLO`
means a worker, which stays connected. Anything else is a client, which sends one
request, reads one answer, and is disconnected.

| Message | Fields | Sent by | Answer |
|---|---|---|---|
| `SUBMIT <timeout> <prio> <cmd>` | seconds ≥ 1, priority 0–9, rest of line | client | `ID <id>` once the job is journalled, or `ERR <reason>` |
| `STATUS <id>` | job id | client | `STATE <id> <state>` or `UNKNOWN <id>` |
| `CANCEL <id>` | job id | client | `CANCELLED <id>`, `FINISHED <id>` or `UNKNOWN <id>` |
| `FETCH <id>` | job id | client | `OUTPUT <id> <n>` + n bytes, `NOTDONE <id>` or `UNKNOWN <id>` |
| `HELLO <K>` | slots | worker, first line | none; the worker then gets `RUN`/`KILL`, or `ERR` |
| `RUN <id> <timeout> <cmd>` | | server | the worker starts the job, and later sends one `RESULT` |
| `KILL <id>` | | server | the worker kills the job and sends `RESULT … CANCELLED` |
| `RESULT <id> <kind> <num> <n>` + n bytes | kind `DONE`/`TIMEOUT`/`CANCELLED`/`SIGNAL` | worker | none; the server journals the final state |

How the answer to fetch ends: with a length prefix. The server sends `OUTPUT <id> <n>`,
then exactly `n` raw bytes, which the client reads with `read_exact`. A job's output can
contain any bytes, newlines included, and may not end with one, so it cannot be read as
lines. Reading until the server closes would not work either, because a complete answer
and a connection that broke halfway would look the same.

From a session with our server over `nc` (`report/evidence/protocol/session.txt`):

```
$ printf 'FETCH T00-1\n' | nc 127.0.0.1 5050 | od -c
0000000    O   U   T   P   U   T       T   0   0   -   1       3  \n   h
0000020    i  \n
$ printf 'CANCEL T00-1\n' | nc 127.0.0.1 5050
FINISHED T00-1
```

The client turns these answers into the lines and exit codes of the contract. If the
server says nothing for 10 seconds, the client gives up instead of waiting forever: it
prints `client: no answer from host:port` and exits with 4
(`report/evidence/protocol/client-timeout.txt`).
