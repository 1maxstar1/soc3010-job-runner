# Team tasks: one Claude Code prompt per member

Each member opens Claude Code in an empty folder on their own computer and pastes
their whole file as the first message (or runs `claude "$(cat <file>)"`). The prompt
clones the repository, teaches the component, guides one real change that the member
writes, collects evidence from real runs, drafts their report section, and opens a pull
request. At the end Claude Code prints a short summary to send to Ayubkhon in Telegram.

| Member | Student ID | Component | Prompt file | Branch | Report section |
|---|---|---|---|---|---|
| Ayubkhon Anvarov (leader) | U2010034 | Operations and report, plus testing and load | [05-ayubkhon-operations.md](05-ayubkhon-operations.md) | `ayubkhon/operations` | 1 and 6, and assembling `report.pdf` |
| Otabek Ibragimov | U2310094 | Protocol and client | [01-otabek-protocol-client.md](01-otabek-protocol-client.md) | `otabek/client-timeout` | 2. The protocol |
| Ruslanbek Bozorov | U2310063 | Scheduler and policy | [02-ruslanbek-scheduler.md](02-ruslanbek-scheduler.md) | `ruslanbek/policy-trace` | 3. The policy and a trace that proves it |
| Denis Tagayev | U2310263 | Worker and limits | [03-denis-worker.md](03-denis-worker.md) | `denis/timeout-grace` | 5. One real failure |
| Abdulbosit Yo'ldoshev | U2310293 | Durability and recovery | [04-abdulbosit-durability.md](04-abdulbosit-durability.md) | `abdulbosit/durability` | 4. Part 2: the journal |

## Deadlines

| By | What each member delivers |
|---|---|
| Sat 12 Dec | GitHub username sent to Ayubkhon; invitation accepted; `bash tests/check.sh` passes on own machine |
| Mon 14 Dec | Pull request open with the real change; all 13 rows still pass |
| Wed 16 Dec | Report section in `report/sections/`, evidence in `report/evidence/` |
| Thu 17 Dec | Mock fair: answer the questions of your component, do one drill live |
| Fri 18 Dec, 23:59 | Upload (Ayubkhon) |
| 21–25 Dec | Fair: own name, camera on, whole slot |

## Before you paste the prompt

1. Send Ayubkhon your GitHub username; accept the invitation to `1maxstar1/soc3010-job-runner`.
2. Have Ubuntu ready: Ubuntu itself, a virtual machine, or WSL on Windows (`wsl --install -d Ubuntu`).
   macOS also works for development (port 5000 is taken by AirPlay there: the prompts use port 5050).
3. Install Claude Code, log in with `gh auth login` (GitHub CLI), and set your own git name and email.

## Rules that do not change

- Never change the command-line contract: program names, every printed line, every exit code.
- Never edit `src/journal.h` or `src/net.h`: they are the course's files.
- `bash tests/check.sh` must print `ALL 13 ROWS PASS` before every push.
- Never push to `main`: push your branch and open a pull request; Ayubkhon merges.
- You must be able to explain every line you commit. Code you cannot explain counts as absent at the fair.
