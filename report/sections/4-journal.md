## 4. Part 2: the journal

**Line format.** `jobs.log` has two kinds of line, and lines are only ever added:
`SUBMIT <id> <timeout> <priority> <submit time> <command>` and `STATE <id> <state>`,
for example `SUBMIT T6-2 20 0 1797584219 sleep 4` and `STATE T6-2 DONE 0`. Every change
goes through `journal_line` in `src/server.c`. It calls `journal_append`, which waits for
`fsync`, and only then calls `apply`, which changes the table. The client gets its id
after that. All of this happens while holding the table's mutex, so the lines are in the
same order as the changes.

**At restart, in order.** (1) Read `jobs.log` from the top and pass each line to `apply`
alone. `apply` never writes, so nothing is journalled twice, and it skips any line it
does not understand. (2) Open the journal for appending; `journal_open` cuts off a
half-written last line. (3) Every job still marked RUNNING gets a new line
`STATE <id> QUEUED`. Its worker's result is lost, so the job runs again from the start.
(4) New ids continue after the highest id in the journal. (5) Only then start listening
on the port. Output is written to `out/<id>` and synced before the job's final line, so
any job that shows DONE can be fetched.

This is `jobs.log` after a real `kill -9` in the middle of T6-2
(`report/evidence/durability/recovery.txt`). The arrows are our notes:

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
After that, T6-1, T6-2 and T6-3 all showed `DONE 0`, `fetch` returned `a` and `c`, and
the next submit got T6-4.

**A command that must not run twice:** `echo "salary paid to Ali" >> payments.txt`. If
the server dies after the worker ran it but before `STATE … DONE` reached the journal,
the job is still RUNNING at restart, so it runs again and the file says Ali was paid
twice. Running `echo hello` twice is harmless. A command that adds to a file, sends a
message or makes a payment is not.
