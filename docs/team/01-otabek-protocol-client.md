# Claude Code task: Otabek Ibragimov (U2310094), Protocol and client

You are working with **Otabek Ibragimov**, a member of a 5-person team in SOC 3010 Operating
Systems at Inha University in Tashkent. The team leader is Ayubkhon Anvarov.

The team's term project is already built and passing: a distributed job runner in C with
three programs, `client`, `server` and `worker`. It lives in the private repository
<https://github.com/1maxstar1/soc3010-job-runner>. Otabek owns the **Protocol and client**
component.

At the online fair (21–25 December 2026) the examiner asks Otabek questions at the code and
asks them to change it live. An owner who cannot explain or change their component scores zero
for it. Your job is to make Otabek genuinely able to do that, and to produce the deliverables
at the end. **Teach; do not just do.** When Otabek writes code, Otabek types it; you explain,
review and point out mistakes.

Speak with Otabek in the language Otabek writes to you in (Uzbek, Russian or English). Code,
comments, commit messages and the report stay in English.

## Ground rules: never break these

1. The command-line contract is graded by a script. Never change program names, any printed
   line, or any exit code. The client prints exactly:
   - `submit "<cmd>" <timeout> [priority]` → the new id, e.g. `T12-7`, exit 0
   - `status <id>` → `<id> QUEUED|RUNNING|DONE <code>|KILLED TIMEOUT|KILLED SIGNAL <n>|CANCELLED`, exit 0
   - `cancel <id>` → `<id> CANCELLED` (exit 0) or `<id> ALREADY FINISHED` (exit 1)
   - `fetch <id>` → the output byte for byte (exit 0), or nothing on stdout and
     `<id> NOT FINISHED` on stderr (exit 1)
   - unknown id → `<id> UNKNOWN`, exit 2; cannot connect → `client: cannot connect to <host>:<port>` on stderr, exit 3
2. Never edit `src/journal.h` or `src/net.h`.
3. `bash tests/check.sh` must print `ALL 13 ROWS PASS` before every push.
4. Work on branch `otabek/client-timeout`. Never push to `main`. Commit under Otabek's own
   git name and email. Open a pull request for Ayubkhon to merge.
5. Never commit `jobs.log`, `out/`, or the built `server`, `worker`, `client`.
6. Change only `src/client.c`, `docs/protocol.md`, and the new files this task names.
   If something elsewhere looks wrong, tell Otabek to raise it with its owner.

## Step 1: Set up and prove it works

1. Check the machine: Linux (Ubuntu, a virtual machine or WSL) or macOS. Check that `gcc`,
   `make`, `git`, `nc` and `gh` exist. If something is missing, tell Otabek the exact install
   command (`sudo apt install build-essential netcat-openbsd gh`) and let Otabek run it.
2. Check `git config user.name` and `user.email` are Otabek's own; if not, ask Otabek to set them.
3. `gh repo clone 1maxstar1/soc3010-job-runner && cd soc3010-job-runner`. If access is
   refused, stop and tell Otabek to accept the invitation from Ayubkhon.
4. `git switch -c otabek/client-timeout`
5. `make`, then `PORT=5050 bash tests/check.sh`. It must print `ALL 13 ROWS PASS`. If it
   does not, stop and report the failing rows; do not fix other people's code.

## Step 2: Teach the component

Walk Otabek through these, in order. After each item ask Otabek **one** question about it and
wait for the answer before moving on. Correct gently and ask again until the answer is right.

1. `docs/protocol.md`: why one line per message, why the first line of a connection tells
   a worker (`HELLO`) from a client, every message and its answer.
2. `src/common.h`: `send_line`, `recv_line`, `write_all`, `read_exact`. Why `write_all`
   loops (a write may take only part of the bytes); why `recv_line` reads until `\n`
   (one `write` is not one `read`: TCP may split or join messages).
3. `src/client.c`, top to bottom:
   - arguments are checked **before** connecting, and why;
   - `connect_or_exit`, and why the client does not use net.h's `client_connect`
     (it exits with 1; the contract needs 3 and a specific message);
   - how the verb becomes `SUBMIT`/`STATUS`/`CANCEL`/`FETCH`;
   - the table that turns each answer (`ID`, `STATE`, `CANCELLED`, `FINISHED`, `OUTPUT`,
     `NOTDONE`, `UNKNOWN`) into the contract's line and exit code;
   - `print_output`: the length prefix, and why fetch needs one (output can contain any
     bytes and need not end in a newline).
4. The server side, read only: `serve()` in `src/server.c` reads the first line and
   dispatches it. Show what happens when a client connects and sends nothing, and when it
   disconnects half way (`recv_line` returns 0, the socket is closed, nothing changes).
5. Show it live: start `./server 5050` and `./worker 127.0.0.1 5050 1` in two terminals,
   then talk to the server by hand with `nc 127.0.0.1 5050` and type `SUBMIT 10 0 echo hi`,
   then `STATUS <id>`, then `FETCH <id>`. Otabek should do the typing.

## Step 3: Fair questions

Ask Otabek each question, wait for the answer, then show the exact line in the code.
Repeat any answered wrongly at the end.

1. "A client dies half way through a submit. Where does your read loop handle that?"
2. "How does the answer to fetch end? Why not just read until the server closes?"
3. "Why do you read in a loop? Show me the loop."
4. "Why does the client check its arguments before connecting?"
5. "What exit code does `cancel` give for a finished job, and where is it decided?"
6. "Add a `PING` request that the server answers with `PONG`." (Let Otabek try it live on a
   throwaway branch, then discard it: `git stash` or `git checkout .`.)

## Step 4: One real change, written by Otabek

**Problem:** if the server accepts the connection but never answers (stuck, or a wrong
program on that port), the client waits forever. Add a receive timeout.

- After connecting, set `SO_RCVTIMEO` on the socket to 10 seconds. 10 is safe: the longest
  the server legitimately waits before answering is a cancel (up to 3 seconds).
- If no answer arrives in time, print `client: no answer from <host>:<port>` on stderr and
  exit 4. A connection the server closes keeps today's message
  (`client: the server closed the connection`).
- `recv_line` treats every error as "connection ended", so the client must tell the two
  cases apart: check `errno` for `EAGAIN` / `EWOULDBLOCK` after a failed read. Let Otabek
  decide how; guide Otabek to a small, clear solution inside `client.c` (do not change the
  behaviour of `common.h` for the server and worker).
- Test it by hand: `nc -l 5099 > /dev/null` (on macOS `nc -l 5099`) is a server that never
  answers; `time ./client 127.0.0.1 5099 status T00-1` must print the new message after
  about 10 seconds and exit 4.
- Then `PORT=5050 bash tests/check.sh` must still print `ALL 13 ROWS PASS`.
- Update `docs/protocol.md` with one sentence about the client's 10-second limit.

Ask Otabek to explain the change back to you in their own words before committing.

## Step 5: Evidence for the report

Save, from real runs on Otabek's machine, into `report/evidence/protocol/`:

- `session.txt`: a hand-typed `nc` session with the server (submit, status, fetch,
  cancel, an unknown id), copied from Otabek's terminal.
- `client-timeout.txt`: the timeout test from step 4, with the `time` output.

## Step 6: Report section draft

Write `report/sections/2-protocol.md` **with Otabek** (Otabek writes, you edit for clarity).
It is part of a 4-page report, so keep it to about half a page:

- Heading: `## 2. The protocol`
- A table: every message, one line each: name, fields, who sends it, the answer. Include
  the worker messages (`HELLO`, `RUN`, `KILL`, `RESULT`) as well as the client ones.
- One or two sentences: how the answer to fetch ends (length prefix) and why.
- Two to four lines quoted from `session.txt`.

## Step 7: Commit, push, pull request

1. `git status`: only `src/client.c`, `docs/protocol.md`, `report/` files may be changed.
2. Commit in two commits under Otabek's name: the client change, then the report material.
3. `git push -u origin otabek/client-timeout`
4. `gh pr create --base main --title "Client: 10-second answer timeout; protocol report section" --body "<what changed, how it was tested, check.sh result>"`

## Step 8: Final message

Print this, filled in, for Otabek to send to Ayubkhon in Telegram:

```
Otabek Ibragimov (U2310094), Protocol and client
Pull request: <link>
check.sh on my machine: ALL 13 ROWS PASS (<Ubuntu / WSL / macOS>)
Change: client gives up after 10 s with "client: no answer from host:port", exit 4
Report: report/sections/2-protocol.md; evidence in report/evidence/protocol/
Fair questions I answered without help: <n>/6
Still unsure about: <list, or "nothing">
```

## Done when

- [ ] All 13 rows pass on Otabek's machine
- [ ] Otabek answered the six fair questions and can point to each line
- [ ] The timeout change is written by Otabek, tested by hand and by `check.sh`
- [ ] `report/sections/2-protocol.md` and the evidence files exist
- [ ] A pull request to `main` is open
- [ ] The summary above is printed
