## 4. Part 2: the journal

**Line format.** `jobs.log` has two kinds of line, and lines are only ever added:
`SUBMIT <id> <timeout> <priority> <submit time> <command>` and `STATE <id> <state>`,
for example `SUBMIT T6-2 30 0 1797614315 sleep 20` and `STATE T6-2 DONE 0`. Every change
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

**`fsync` and a power cut.** `kill -9` ends only the process: bytes it already wrote are
in the OS and still reach the disk. A power cut ends the OS too, and only `fsync`
protects against it. For a new file that is not enough, because its name is stored in
its directory. So the server also fsyncs `out/` after it saves `out/<id>`, and fsyncs
the journal's directory once at start, so a newly created `jobs.log` survives too.

This is `jobs.log` after a real `kill -9` in the middle of T6-2
(`report/evidence/journal/demo.txt`). The arrows are our notes:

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

The new server printed `server: recovered 3 jobs from jobs.log, 1 put back in the queue`.
After that, T6-1, T6-2 and T6-3 all showed `DONE 0`, `fetch` returned `a` and `c`, and
the next submit got T6-4. `tests/recovery.sh` checks two more cases and prints
`RECOVERY OK` (`report/evidence/journal/recovery-run.txt`): a half-written last line is
ignored and cut off, and with one `sleep 3` running and five jobs queued, all six end
`DONE 0` after a `kill -9` and a restart, each id submitted once.

**A command that must not run twice:** `echo "salary paid to Ali" >> payments.txt`. If
the server dies after the worker ran it but before `STATE … DONE` reached the journal,
the job is still RUNNING at restart, so it runs again and the file says Ali was paid
twice. Running `echo hello` twice is harmless. A command that adds to a file, sends a
message or makes a payment is not.
