# Claude Code task: Ruslanbek Bozorov (U2310063), Scheduler and policy

You are working with **Ruslanbek Bozorov**, a member of a 5-person team in SOC 3010
Operating Systems at Inha University in Tashkent. The team leader is Ayubkhon Anvarov.

The team's term project is already built and passing: a distributed job runner in C with
three programs, `client`, `server` and `worker`. It lives in the private repository
<https://github.com/1maxstar1/soc3010-job-runner>. Ruslanbek owns the **Scheduler and
policy** component: the job queue, the policy (priority with aging), and the dispatch
decision: which job runs next, and on which worker.

At the online fair (21–25 December 2026) the examiner asks Ruslanbek questions at the code
and asks them to change it live, for example "switch to FIFO now". An owner who cannot
explain or change their component scores zero for it. Your job is to make Ruslanbek
genuinely able to do that, and to produce the deliverables at the end. **Teach; do not just
do.** When code is written, Ruslanbek types it; you explain, review and point out mistakes.

Speak with Ruslanbek in the language they write to you in (Uzbek, Russian or English). Code,
comments, commit messages and the report stay in English.

## Ground rules: never break these

1. The command-line contract is graded by a script. Never change program names, any printed
   line of the client, or any exit code. The server's first line stays exactly
   `server: listening on port <port>`; its other lines are free.
2. Never edit `src/journal.h` or `src/net.h`.
3. Every change of a job's state goes through `set_state()` / `journal_line()`. The
   scheduler never writes `j->st = ...` itself. That is the durability owner's rule, and it
   is what keeps jobs safe after `kill -9`.
4. `bash tests/check.sh` must print `ALL 13 ROWS PASS` before every push.
5. Work on branch `ruslanbek/policy-trace`. Never push to `main`. Commit under Ruslanbek's
   own git name and email. Open a pull request for Ayubkhon to merge.
6. Never commit `jobs.log`, `out/`, or the built binaries.
7. In `src/server.c` change only the scheduler's functions (`effective_prio`, `pick_next`,
   `free_worker`, `dispatch`) and the `AGE_STEP` constant. Abdulbosit owns the rest of that
   file; Ayubkhon will merge both. New files go where this task says.

## Step 1: Set up and prove it works

1. Check the machine: Linux (Ubuntu, a virtual machine or WSL) or macOS. Check that `gcc`,
   `make`, `git`, `nc` and `gh` exist. If something is missing, tell Ruslanbek the install
   command (`sudo apt install build-essential netcat-openbsd gh`) and let them run it.
2. Check `git config user.name` and `user.email` are Ruslanbek's own.
3. `gh repo clone 1maxstar1/soc3010-job-runner && cd soc3010-job-runner`. If access is
   refused, stop and tell Ruslanbek to accept the invitation from Ayubkhon.
4. `git switch -c ruslanbek/policy-trace`
5. `make`, then `PORT=5050 bash tests/check.sh`. It must print `ALL 13 ROWS PASS`. If not,
   stop and report the failing rows; do not fix other people's code.

## Step 2: Teach the component

Walk Ruslanbek through these in `src/server.c`. After each item ask **one** question and
wait for the answer before moving on; correct gently and ask again until it is right.

1. The comment at the top of the file: one table, one mutex, every change through
   `journal_line()`, and the policy in two sentences.
2. `struct worker`: `slots` (its K) and `free`. Where `free` goes down (`dispatch`) and up
   (a `RESULT` arrives in `serve_worker`). Why K=1 means "never two jobs at once".
3. `effective_prio`: own priority (0–9, 9 highest, default 0) plus 1 for every `AGE_STEP`
   (5) seconds waited, at most 9. Work an example on paper: a priority-0 job that has waited
   23 seconds has effective priority 4.
4. `pick_next`: highest effective priority wins; `>` (not `>=`) makes the oldest job win a
   tie, because jobs are scanned oldest first. So with no priorities the policy is FIFO.
5. `free_worker`: the worker with the most free slots.
6. `dispatch`: the loop "while a worker is free and a job waits"; `set_state(j, "RUNNING")`
   comes **before** the `RUN` line is sent. Find every caller: submit, worker connects,
   `RESULT` arrives, worker disconnects. Why there is no timer: a choice is only made when a
   slot frees or a job arrives, and aging is computed at that moment.
7. Why `dispatch` always runs with the mutex held (two threads must never give the same job
   to two workers).
8. Show it live: start `./server 5050` and `./worker 127.0.0.1 5050 1`, submit
   `sleep 5` with priority 0, then `echo low` with priority 0 and `echo high` with
   priority 9, and read the server's `sent ...` lines together. Ruslanbek types the commands.

## Step 3: Fair questions

Ask each question, wait for the answer, then show the exact lines. Repeat any that were
answered wrongly at the end.

1. "What starves under plain priority, and what stops it here?"
2. "Prove your policy works. Where is the trace from?"
3. "Switch to FIFO now." (Done live on a throwaway branch, then discarded.)
4. "Switch to shortest job first: the smallest timeout runs first." (Same: try, then discard.)
5. "Two workers, one with K=2, one with K=1. Which gets the next job, and why?"
6. "A job is QUEUED and a worker finishes. Walk me from the RESULT line to the next RUN line."
7. "Why not a multi-level feedback queue?" (It is preemptive: the server would have to tell
   the worker to pause and resume jobs with SIGSTOP/SIGCONT; far more code to defend.)

## Step 4: One real change, written by Ruslanbek

Two small pieces of work that make the policy provable:

**A. Show the queue in the dispatch line.** Add the number of jobs still waiting to the
`server: sent ...` line, e.g.
`server: sent T12-9 to worker 1 (priority 0, waited 26s, effective 5, 3 still queued)`.
Count QUEUED jobs after the pick. Keep it inside the scheduler's functions.

**B. `tests/policy_trace.sh`: a script that produces the trace for the report.** Ruslanbek
designs it; guide them to this scenario (one worker, K=1, port from `$PORT`, default 5050):

1. Delete `jobs.log` and `out/`, start the server and the worker, logging the server to a file.
2. Submit a blocker, `sleep 4` with priority 0, so the queue can build up.
3. Submit LOW: `echo low` with priority 0.
4. For about 32 seconds, submit `sleep 3` with priority 5 every 2 seconds. They arrive
   faster than the worker finishes them, so the queue never empties.
5. Expected: the priority-5 jobs overtake LOW at first; once LOW has waited 25 seconds its
   effective priority reaches 5, it ties with the priority-5 jobs, and the older job (LOW)
   wins. LOW then runs while priority-5 jobs are still waiting.
6. Wait until everything is done, stop both programs with `kill -TERM`, and write the
   server's `accepted` and `sent` lines to `report/evidence/policy/trace.txt`.
7. The script checks the expectation itself (LOW was sent after at least one priority-5
   job, and before the last priority-5 job) and prints `POLICY TRACE OK` or what went wrong.

Then `PORT=5050 bash tests/check.sh` must still print `ALL 13 ROWS PASS`. Ask Ruslanbek to
explain both changes back to you in their own words before committing.

## Step 5: Evidence for the report

From a real run on Ruslanbek's machine, keep in `report/evidence/policy/`:

- `trace.txt`, produced by `tests/policy_trace.sh`
- `run.txt`: the terminal output of that run, including `POLICY TRACE OK`

## Step 6: Report section draft

Write `report/sections/3-policy.md` **with Ruslanbek** (Ruslanbek writes, you edit for
clarity). It is part of a 4-page report, so keep it to about half a page:

- Heading: `## 3. The policy and a trace that proves it`
- The policy in exactly two sentences.
- 8–15 lines quoted from `trace.txt`, with two or three sentences that point at the lines
  proving each claim: a higher priority overtakes; an aged job is no longer starved; ties
  go to the oldest.
- One sentence naming the command that produced the trace (`tests/policy_trace.sh`).

## Step 7: Commit, push, pull request

1. `git status`: only `src/server.c` (scheduler functions), `tests/policy_trace.sh` and
   `report/` files may be changed.
2. Commit under Ruslanbek's name: the dispatch-line change, the trace script, the report.
3. `git push -u origin ruslanbek/policy-trace`
4. `gh pr create --base main --title "Scheduler: queue length in dispatch log; policy trace script and report section" --body "<what changed, how it was tested, check.sh result>"`

## Step 8: Final message

Print this, filled in, for Ruslanbek to send to Ayubkhon in Telegram:

```
Ruslanbek Bozorov (U2310063), Scheduler and policy
Pull request: <link>
check.sh on my machine: ALL 13 ROWS PASS (<Ubuntu / WSL / macOS>)
Change: queue length in the dispatch line; tests/policy_trace.sh -> POLICY TRACE OK
Report: report/sections/3-policy.md; evidence in report/evidence/policy/
Fair questions I answered without help: <n>/7
Still unsure about: <list, or "nothing">
```

## Done when

- [ ] All 13 rows pass on Ruslanbek's machine
- [ ] Ruslanbek answered the seven fair questions and did the FIFO switch live
- [ ] Both changes are written by Ruslanbek; `tests/policy_trace.sh` prints `POLICY TRACE OK`
- [ ] `report/sections/3-policy.md` and the evidence files exist
- [ ] A pull request to `main` is open
- [ ] The summary above is printed
