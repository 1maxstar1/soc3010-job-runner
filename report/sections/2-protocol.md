## 2. The protocol

Everything runs over TCP, and every message is one line ending in `\n`. TCP is a
stream, so one `write` can arrive in several `read`s and two `write`s can arrive in one.
`recv_line` therefore reads until `\n`, and `write_all` and `read_exact` loop until every
byte is through. The first line of a connection says who is talking: `HELLO` is a worker,
which stays connected; anything else is a client, which sends one request, reads one
answer, and is disconnected.

| Message | Fields | Sent by | Answer |
|---|---|---|---|
| `SUBMIT <timeout> <prio> <cmd>` | seconds ≥ 1, priority 0–9, rest of line | client | `ID <id>` once the job is journalled, or `ERR <reason>` |
| `STATUS <id>` | job id | client | `STATE <id> <state>` or `UNKNOWN <id>` |
| `CANCEL <id>` | job id | client | `CANCELLED <id>`, `FINISHED <id>` or `UNKNOWN <id>` |
| `FETCH <id>` | job id | client | `OUTPUT <id> <n>` + n bytes, `NOTDONE <id>` or `UNKNOWN <id>` |
| `HELLO <K>` | slots | worker, first line | none; the worker now gets `RUN`/`KILL`, or `ERR` |
| `RUN <id> <timeout> <cmd>` | | server | the worker starts the job, later one `RESULT` |
| `KILL <id>` | | server | the worker kills the job and sends `RESULT … CANCELLED` |
| `RESULT <id> <kind> <num> <n>` + n bytes | kind `DONE`/`TIMEOUT`/`CANCELLED`/`SIGNAL` | worker | none; the server journals the final state |

**How the answer to fetch ends.** With a length prefix: `OUTPUT <id> <n>`, then exactly
`n` raw bytes, read with `read_exact`. A job's output may contain any bytes, newlines
included, and need not end in one, so it cannot be read as lines; and "read until the
server closes" could not tell a complete answer from a connection that broke half way.

From a session with our server over `nc` (`report/evidence/protocol/session.txt`):

```
$ printf 'FETCH T00-1\n' | nc 127.0.0.1 5050 | od -c
0000000    O   U   T   P   U   T       T   0   0   -   1       3  \n   h
0000020    i  \n
$ printf 'CANCEL T00-1\n' | nc 127.0.0.1 5050
FINISHED T00-1
```

The client turns these answers into the contract's lines and exit codes, and since this
term it gives up after 10 seconds without an answer (`client: no answer from host:port`,
exit 4) instead of waiting forever on a stuck server
(`report/evidence/protocol/client-timeout.txt`).
