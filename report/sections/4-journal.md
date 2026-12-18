## 4. Part 2: the journal

**Line format.** `jobs.log` holds two kinds of line, and we only ever add lines:
`SUBMIT <id> <timeout> <priority> <submit time> <command>` and `STATE <id> <state>`,
for example `SUBMIT T6-2 20 0 1797584219 sleep 4` and `STATE T6-2 DONE 0`. Every change
goes through `journal_line` in `src/server.c`: it calls `journal_append` (which waits for
`fsync`) and only then `apply`, which changes the table; the id is sent to the client
after that. All of it happens under the table's mutex, so the lines are in the order of
the changes.

**At restart, in order.** (1) Read `jobs.log` from the top and give every line to `apply`
alone, which never writes, so nothing is journalled twice; a line it does not understand
is skipped. (2) Open the journal for adding lines; `journal_open` cuts off a half-written
last line. (3) Every job that is still RUNNING gets a new line `STATE <id> QUEUED`: its
worker's result is lost, so it runs again from the start. (4) New ids continue after the
highest id in the journal. (5) Only now listen on the port. Output is written to
`out/<id>` and synced before the job's final line, so a job that reads DONE can always
be fetched.

From a real `kill -9` in the middle of T6-2 (`report/evidence/durability/recovery.txt`),
`jobs.log` after the restart; the arrows are our notes:

```
SUBMIT T6-1 10 0 1797584217 echo a
STATE T6-1 RUNNING
STATE T6-1 DONE 0
SUBMIT T6-2 20 0 1797584219 sleep 4
STATE T6-2 RUNNING
SUBMIT T6-3 10 0 1797584219 echo c       <- the last line before kill -9
STATE T6-2 QUEUED                        <- added by the new server at start
STATE T6-2 RUNNING
STATE T6-2 DONE 0
STATE T6-3 RUNNING
STATE T6-3 DONE 0
```

The new server printed `server: recovered 3 jobs from jobs.log, 1 put back in the queue`.
Afterwards T6-1, T6-2 and T6-3 all answered `DONE 0`, `fetch` returned `a` and `c`, and
the next submit got T6-4.

**A command that must not run twice:** `echo "salary paid to Ali" >> payments.txt`. If
the server dies after the worker ran it but before `STATE … DONE` reached the journal,
the job is RUNNING at restart, runs again, and the file says Ali was paid twice. `echo
hello` can be repeated; a command that adds, sends or pays cannot.
