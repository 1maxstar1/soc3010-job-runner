## 4. Part 2: the journal

**Line format.** `jobs.log` has two kinds of line, and lines are only ever added:
`SUBMIT <id> <timeout> <priority> <submit time> <command>` and `STATE <id> <state>`,
for example `SUBMIT T6-2 30 0 1797614315 sleep 20` and `STATE T6-2 DONE 0`. Every change
goes through `journal_line` in `src/server.c`. It calls `journal_append`, which waits for
`fsync`, and only then calls `apply`, which changes the table. The client gets its id
after that, and all of it runs under the table's mutex.

**At restart, in order.** (1) Read `jobs.log` from the top and pass each line to `apply`
alone; `apply` never writes, so nothing is journalled twice. (2) Open the journal for appending; `journal_open` cuts off a
half-written last line. (3) Every job still marked RUNNING gets a new line
`STATE <id> QUEUED` and runs again from the start.
(4) New ids continue after the highest id in the journal. (5) Only then start listening
on the port. Output is written to `out/<id>` and synced before the job's final line, so
any job that shows DONE can be fetched.

**`fsync`.** `kill -9` ends only the process, so written bytes still reach the disk; a
power cut ends the OS too, and only `fsync` protects against it. A new file's name lives
in its directory, so we also fsync `out/` and, once at start, the journal's directory.

`jobs.log` after a real `kill -9` during T6-2 (`report/evidence/journal/demo.txt`):

```
SUBMIT T6-1 10 0 1797614314 echo a
STATE T6-1 RUNNING
STATE T6-1 DONE 0
SUBMIT T6-2 30 0 1797614315 sleep 20
STATE T6-2 RUNNING
SUBMIT T6-3 10 0 1797614315 echo c       <- the last line before kill -9
STATE T6-2 QUEUED                        <- added by the new server at start
STATE T6-2 RUNNING
STATE T6-2 DONE 0
STATE T6-3 RUNNING
STATE T6-3 DONE 0
```

The new server printed `server: recovered 3 jobs from jobs.log, 1 put back in the queue`;
then T6-1, T6-2 and T6-3 all showed `DONE 0`, `fetch` returned `a` and `c`, and
the next submit got T6-4. `tests/recovery.sh` also checks a half-written last line and
six queued jobs surviving a `kill -9`: `RECOVERY OK`.

**A command that must not run twice:** `echo "salary paid to Ali" >> payments.txt`. If
the server dies after the worker ran it but before `STATE … DONE` reached the journal,
the job is still RUNNING at restart, so it runs again and the file says Ali was paid
twice.
