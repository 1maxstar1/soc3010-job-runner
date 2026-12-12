# Claude Code task: Abdulbosit Yo'ldoshev (U2310293), Durability and recovery

You are working with **Abdulbosit Yo'ldoshev**, a member of a 5-person team in SOC 3010
Operating Systems at Inha University in Tashkent. The team leader is Ayubkhon Anvarov.

The team's term project is already built and passing: a distributed job runner in C with
three programs, `client`, `server` and `worker`. It lives in the private repository
<https://github.com/1maxstar1/soc3010-job-runner>. Abdulbosit owns the **Durability and
recovery** component: the job table and its states, cancel, what happens when a worker
disconnects, and Part 2: the journal `jobs.log` that lets the server lose no accepted job,
even after `kill -9`.

At the online fair (21–25 December 2026) the examiner asks Abdulbosit questions at the code
and asks them to change it live. **The durability owner must show the line that is written
before the answer.** An owner who cannot explain or change their component scores zero for
it. Your job is to make Abdulbosit genuinely able to do that, and to produce the
deliverables at the end. **Teach; do not just do.** When code is written, Abdulbosit types
it; you explain, review and point out mistakes.

Speak with Abdulbosit in the language they write to you in (Uzbek, Russian or English).
Code, comments, commit messages and the report stay in English.

## Ground rules: never break these

1. The command-line contract is graded by a script. Never change program names, any printed
   line of the client, or any exit code. The server's first line stays exactly
   `server: listening on port <port>`.
2. Never edit `src/journal.h` (the course's file, it must stay unchanged) or `src/net.h`.
3. The journal rule: the line is on the disk **before** the table changes and **before**
   the client gets an answer. `apply()` changes the table and never writes the journal.
4. `bash tests/check.sh` must print `ALL 13 ROWS PASS` before every push.
5. Work on branch `abdulbosit/durability`. Never push to `main`. Commit under Abdulbosit's
   own git name and email. Open a pull request for Ayubkhon to merge.
6. Never commit `jobs.log`, `out/`, or the built binaries.
7. In `src/server.c` change only the durability functions (`apply`, `journal_line`,
   `set_state`, `save_output`, `recover`, and the journal parts of `do_submit`, `do_cancel`,
   `serve_worker`). Ruslanbek owns the scheduler functions in the same file; Ayubkhon will
   merge both. New files go where this task says.

## Step 1: Set up and prove it works

1. Check the machine: Linux (Ubuntu, a virtual machine or WSL) or macOS. Check `gcc`,
   `make`, `git`, `nc`, `gh`. If something is missing, tell Abdulbosit the install command
   (`sudo apt install build-essential netcat-openbsd gh`) and let them run it.
2. Check `git config user.name` and `user.email` are Abdulbosit's own.
3. `gh repo clone 1maxstar1/soc3010-job-runner && cd soc3010-job-runner`. If access is
   refused, stop and tell Abdulbosit to accept the invitation from Ayubkhon.
4. `git switch -c abdulbosit/durability`
5. `make`, then `PORT=5050 bash tests/check.sh`. It must print `ALL 13 ROWS PASS`. If not,
   stop and report the failing rows.

## Step 2: Teach the component

Walk Abdulbosit through these. After each item ask **one** question and wait for the answer
before moving on; correct gently and ask again until it is right.

1. `src/journal.h`, all of it: `journal_open` (O_APPEND, and cutting a torn last line),
   `journal_append` (one `write` for the whole line, then `fsync`), `journal_read_open`,
   `journal_next` (a last line without `\n` is dropped).
2. The three rules at the top of `src/server.c`: one table under one mutex; every change
   through `journal_line()`; `apply()` is the only code that changes a job and never writes.
3. The two line formats: `SUBMIT <id> <timeout> <prio> <submit time> <command>` and
   `STATE <id> <state>`. Read a real `jobs.log` together after a few jobs.
4. `apply`: how a SUBMIT line creates a job and moves `njobs` (that is why ids continue
   after a restart); how a STATE line changes the state; a line it does not understand is
   skipped.
5. `journal_line` and `set_state`: write, wait for the disk, then `apply`. What happens if
   the write fails (nothing changes, the client gets `ERR journal`, no id).
6. `do_submit`: find the line written before the answer: `journal_line(jl)` runs, and only
   later `send_line(fd, "ID %s", ...)`. **Abdulbosit must be able to show this in seconds.**
7. `serve_worker`, the RESULT part: `save_output` (output file written and fsynced)
   **before** `set_state` journals the job as finished. Why that order.
8. `serve_worker`, the disconnect part: RUNNING jobs on that worker go back to QUEUED (or
   CANCELLED if a cancel was waiting).
9. `do_cancel`: QUEUED → CANCELLED at once; RUNNING → `KILL` to the worker, then wait (up
   to 3 seconds) on the condition variable for the worker's report.
10. `recover`, in order: replay every line through `apply` alone; open the journal for
    appending (which cuts a torn line); every RUNNING job → QUEUED, journalled. Only then
    does `main` listen.
11. Show it live, Abdulbosit typing: server and worker; submit `echo a`, `sleep 20`,
    `echo c`; `kill -9` the server while `sleep 20` runs; `kill -TERM` the worker; start
    both again; `cat jobs.log`; `status` of all three; a new submit gets the next id.

## Step 3: Fair questions

Ask each question, wait for the answer, then show the exact lines. Repeat any that were
answered wrongly at the end.

1. "Show me the line that is written before the answer."
2. "`kill -9` versus a power cut: what protects you against each?" (`kill -9` ends the
   process, not the OS, so bytes already written still reach the disk; a power cut ends
   the OS too, and only `fsync` protects against it.)
3. "The server died while writing a line. What happens at restart?"
4. "Why must `apply` never write to the journal?" (The replay would write every line again.)
5. "A job was RUNNING when the server died. What happens to it, and why may it run twice?"
6. "How do ids continue after a restart?"
7. "I cancel a running job. Which processes notice, and how?"
8. "Name one command that must not run twice, and why."

## Step 4: One real change, written by Abdulbosit

**A. Make new files survive a power cut.** `fsync` on a file makes its bytes durable, but a
**new** file's name lives in its directory, and the directory must be fsynced too, or after
a power cut the file may be missing. Two places in `src/server.c`:

- after `save_output` creates and fsyncs `out/<id>`, fsync the `out` directory
  (`open(OUT_DIR, O_RDONLY)`, `fsync`, `close`);
- in `recover`, after `journal_open`, fsync the current directory (`"."`) once, so a newly
  created `jobs.log` is durable too.

`journal.h` stays unchanged: both fsyncs live in `server.c`.

**B. `tests/recovery.sh`: tests for the journal beyond row 13.** Abdulbosit designs it;
guide them to two cases (port from `$PORT`, default 5050):

1. *Torn last line:* run a job to `DONE 0`; `kill -9` the server; append a half line with
   no newline (`printf 'STATE <that job id> RUN' >> jobs.log`); restart. Expect: `status` still
   `DONE 0` (the torn line is ignored), `jobs.log` ends with a newline again (`tail -c 1
   jobs.log | od -c`), and the next submit gets the next id.
2. *Nothing queued is lost:* worker with K=1; submit one `sleep 3` and then five `echo`
   jobs; `kill -9` the server while they wait; `kill -TERM` the worker; restart both. Expect:
   all six end `DONE 0`, every `fetch` of an `echo` job returns its text, and no id appears
   twice in `jobs.log` SUBMIT lines.
3. The script prints `RECOVERY OK`, or which check failed.

Then `PORT=5050 bash tests/check.sh` must still print `ALL 13 ROWS PASS`. Ask Abdulbosit to
explain both changes back to you in their own words before committing.

## Step 5: Evidence for the report

From real runs on Abdulbosit's machine, keep in `report/evidence/journal/`:

- `jobs.log` from the live demo in step 2.11, and the server's output of the restart
  (`server: recovered ... put back in the queue`)
- `recovery-run.txt`: the output of `tests/recovery.sh` with `RECOVERY OK`

## Step 6: Report section draft

Write `report/sections/4-journal.md` **with Abdulbosit** (Abdulbosit writes, you edit for
clarity). It is part of a 4-page report, so keep it to about two thirds of a page:

- Heading: `## 4. Part 2: the journal`
- The line format: the two kinds of line, with 5–8 real lines from the evidence `jobs.log`.
- What the server does at restart, as a numbered list, in order.
- One command that must not run twice, and why: for example a job that appends a payment
  line to a ledger file, or sends an email. If the server dies while it runs, it goes back
  to QUEUED and runs again from the start, so the effect happens twice.
- One sentence on `fsync`: what it protects against that `kill -9` does not need.

## Step 7: Commit, push, pull request

1. `git status`: only `src/server.c` (durability functions), `tests/recovery.sh` and
   `report/` files may be changed.
2. Commit under Abdulbosit's name: the directory fsyncs, the recovery tests, the report.
3. `git push -u origin abdulbosit/durability`
4. `gh pr create --base main --title "Durability: fsync directories; recovery tests; journal report section" --body "<what changed, how it was tested, check.sh result>"`

## Step 8: Final message

Print this, filled in, for Abdulbosit to send to Ayubkhon in Telegram:

```
Abdulbosit Yo'ldoshev (U2310293), Durability and recovery
Pull request: <link>
check.sh on my machine: ALL 13 ROWS PASS (<Ubuntu / WSL / macOS>)
Change: fsync of out/ and of the journal's directory; tests/recovery.sh -> RECOVERY OK
Report: report/sections/4-journal.md; evidence in report/evidence/journal/
Fair questions I answered without help: <n>/8
Still unsure about: <list, or "nothing">
```

## Done when

- [ ] All 13 rows pass on Abdulbosit's machine
- [ ] Abdulbosit answered the eight fair questions and shows the line written before the answer in seconds
- [ ] Both changes are written by Abdulbosit; `tests/recovery.sh` prints `RECOVERY OK`
- [ ] `report/sections/4-journal.md` and the evidence files exist
- [ ] A pull request to `main` is open
- [ ] The summary above is printed
