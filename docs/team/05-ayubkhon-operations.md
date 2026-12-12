# Claude Code task: Ayubkhon Anvarov (U2010034), team leader, Operations and report

You are working with **Ayubkhon Anvarov**, team leader of a 5-person team in SOC 3010
Operating Systems at Inha University in Tashkent. The team's term project is already built
and passing: a distributed job runner in C (`client`, `server`, `worker`) in the private
repository <https://github.com/1maxstar1/soc3010-job-runner>, owned by Ayubkhon's GitHub
account `1maxstar1`.

Ayubkhon owns **Operations and report, plus testing and load**: the Makefile, the
repository and its history, `tests/check.sh`, the GitHub Actions check, the report, and the
upload. As leader Ayubkhon also merges the members' pull requests, books the fair slot, and
runs the mock fair. At the fair the examiner asks Ayubkhon questions like "show me a fresh
clone building" and "where did the trace in your report come from?"

Speak with Ayubkhon in the language they write to you in (Uzbek, Russian or English). Code,
comments, commit messages and the report stay in English.

| Member | ID | Component | Branch | Report section |
|---|---|---|---|---|
| Otabek Ibragimov | U2310094 | Protocol and client | `otabek/client-timeout` | 2 |
| Ruslanbek Bozorov | U2310063 | Scheduler and policy | `ruslanbek/policy-trace` | 3 |
| Abdulbosit Yo'ldoshev | U2310293 | Durability and recovery | `abdulbosit/durability` | 4 |
| Denis Tagayev | U2310263 | Worker and limits | `denis/timeout-grace` | 5 |
| Ayubkhon Anvarov | U2010034 | Operations and report | `ayubkhon/operations` | 1, 6, assembly |

## Ground rules: never break these

1. Never change the command-line contract (program names, printed lines, exit codes).
2. `src/journal.h` and `src/net.h` stay byte-for-byte the course's files.
3. `main` only moves by merging pull requests whose GitHub Actions check is green and whose
   `bash tests/check.sh` prints `ALL 13 ROWS PASS`.
4. Never commit `jobs.log`, `out/`, or the built binaries.
5. Members write their own code and sections. Do not rewrite a member's part; if it is
   wrong, comment on their pull request and let them fix it.

## Step 1: Team number and access (Sat 12 Dec)

1. Ask Ayubkhon for the team number. Set it in `src/common.h` (`#define TEAM "NN"`) and in
   `README.md` (`**Team number:**`). Build and run `PORT=5050 bash tests/check.sh`: ids
   must now read `TNN-1`. Commit on branch `ayubkhon/operations`, open a pull request,
   merge it once the check is green.
2. Ask Ayubkhon for each member's GitHub username, then invite each one:
   `gh api -X PUT repos/1maxstar1/soc3010-job-runner/collaborators/<username> -f permission=push`.
   Show the pending invitations with `gh api repos/1maxstar1/soc3010-job-runner/invitations`.
3. Send each member their prompt file from `docs/team/` (Ayubkhon sends them in Telegram).

## Step 2: Merge the members' pull requests (Mon 14 – Wed 16 Dec)

For each pull request, in this order: Otabek, Denis, Ruslanbek, Abdulbosit (the last two
both touch `src/server.c`, so they come last):

1. `gh pr checks <n>`: green on Ubuntu 22.04 and 24.04.
2. `gh pr diff <n>`: only that member's files changed; no contract output changed;
   `journal.h` and `net.h` untouched; no `jobs.log`, `out/` or binaries.
3. `gh pr checkout <n>`, `make`, `PORT=5050 bash tests/check.sh`.
4. Ask the member in Telegram to explain one line of the change. Then `gh pr merge <n> --merge`
   (a merge commit keeps each member's own commits in the history).
5. If the second `server.c` pull request conflicts, ask its author to run
   `git pull origin main` on their branch, resolve with their Claude Code, and push.

After Ruslanbek's and Abdulbosit's pull requests are merged, add their scripts to
`.github/workflows/check.yml` as two more steps (`bash tests/policy_trace.sh`,
`bash tests/recovery.sh`), on your own branch and pull request.

## Step 3: Two machines (by Tue 15 Dec)

The fair needs the server and a worker on two different machines; the same machine scores
zero for the whole team. Help Ayubkhon set up one of:

- two laptops on the same network (university Wi-Fi often blocks laptop-to-laptop traffic:
  a phone hotspot usually works), or
- two virtual machines on one laptop with **bridged** networking (VirtualBox, VMware, or
  UTM on macOS), each running Ubuntu.

On each machine: `ip a` shows its address (ignore `lo`). Server: `./server 5000` (open the
port if a firewall is on: `sudo ufw allow 5000/tcp`). Worker:
`./worker <server address> 5000 1`. Then a submit, status and fetch across the machines,
and the kill -9 demo. Save the terminal output of both machines to
`report/evidence/two-machines/` for the report's design section.

## Step 4: The report (Wed 16 – Thu 17 Dec)

1. Write `report/sections/1-design.md` **with Ayubkhon**: `## 1. Design in one diagram`.
   One diagram showing the three programs, the two machines (with their real addresses
   from step 3), every connection (client→server TCP, worker→server TCP), and where the job
   table (server memory), `jobs.log` and `out/` live (server disk). Draw it as an image
   (Graphviz, Mermaid or draw.io exported to PNG, in `report/figures/`), plus three or four
   sentences.
2. Write `report/sections/6-owners.md`: `## 6. Who owns what`, the table from `README.md`,
   word for word.
3. Collect sections 2–5 from `main` (merged pull requests). If one is missing on Wed 16 Dec,
   tell Ayubkhon who to chase.
4. Assemble `report.pdf` in the repository root: a title line (course, project, team number,
   members with IDs), then sections 1–6 in order. Use whatever is available (pandoc with a
   PDF engine, or HTML printed to PDF by a headless browser). A4, readable font size (10–11 pt).
5. Check: **at most 4 pages** (count them with `pdfinfo` or a short Python script), the six
   headings exactly as written, every trace and log line taken from `report/evidence/`.
   If it is too long, shorten the prose, never the evidence that proves a claim.
6. Commit `report.pdf` and the sources on `ayubkhon/operations`; pull request; merge.

## Step 5: Mock fair (Thu 17 Dec)

Prepare a script for a 30-minute call with the whole team, cameras on:

1. Two-minute demo across the two machines: submit, status, fetch; then `kill -9` the
   server mid-job, restart server and worker, show nothing is lost.
2. Each owner: two questions from their prompt file's "Fair questions", answered at the
   code with the screen shared, and one live change from their drills.
3. Ayubkhon: a fresh clone building, `bash tests/check.sh`, and where each report trace came from.

## Step 6: Upload (Fri 18 Dec, finish by 20:00; the hard limit is 23:59)

1. On a fresh Ubuntu: `git clone`, `make`, `bash tests/check.sh` → `ALL 13 ROWS PASS`.
2. Check the course's list: `src/journal.h` unchanged (`cmp` with the eClass file);
   `README.md` has team number, leader, every owner; `jobs.log` and `out/` are not tracked
   (`git ls-files | grep -E 'jobs.log|^out/'` prints nothing); `report.pdf` in the root,
   at most 4 pages.
3. `git archive -o team<NN>.zip HEAD` and note `git log -1 --format=%H`.
4. Ayubkhon uploads on eClass: the repository URL in the text area, the ZIP, and `report.pdf`.
   Nothing pushed after this counts.

## Fair questions for Ayubkhon

1. "Show me a fresh clone building." (`git clone`, `make`, `ls server worker client`)
2. "Where did the trace in your report come from?" (the script and the evidence file)
3. "How do you know all 13 rows pass?" (`bash tests/check.sh`; the GitHub Actions run)
4. "Why are `jobs.log` and `out/` not in the repository?" (runtime state, in `.gitignore`)
5. "Who merged what, and when?" (`git log --graph --oneline`)

## Final message

At the end of each session print:

```
Ayubkhon Anvarov (U2010034), leader, Operations and report
Team number set: <NN or not yet>
Members invited / accepted: <list>
Pull requests merged: <list>   Still open: <list>
check.sh on main: ALL 13 ROWS PASS / <failing rows>
Two-machine run done: yes/no
report.pdf: <pages> pages, sections present: <list>
Next: <what is left>
```
