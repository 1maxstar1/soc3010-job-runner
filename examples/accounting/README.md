# Example: an accounting day on the job runner

Small shell scripts that turn the job runner into a toy bookkeeping back office.
Each script is an ordinary job: the client submits it, the worker runs it, and
the result comes back with `fetch`. Nothing here changes the three programs.

| Script | What it does |
|---|---|
| `post.sh <id> <debit> <credit> <amount> <text>` | adds one entry to `ledger.csv` |
| `post_safe.sh` (same arguments) | the same, but skips an id that is already in the ledger |
| `balance.sh` | debit and credit turnover per account, and whether they match |
| `month_end.sh [seconds]` | a slow report (default 6 s) |
| `slow_post.sh <script> <arguments>` | posts, then works 4 s more: the window for a crash |

Account numbers follow the Uzbek chart of accounts: 4010 receivables from
customers, 5110 the bank account, 6010 payables to suppliers, 6710 salaries,
9010 sales revenue.

## Run it

```bash
make
bash examples/accounting/demo.sh      # about 40 s, ends with ACCOUNTING DEMO OK
```

The demo starts its own server and one worker (K=1) on port 5050 and shows five things:

1. Urgent entries (priority 9) overtake a month-end report (priority 0) that was
   submitted before them. The report runs last and sees all four entries.
2. A report that hangs is killed at its 3-second limit: `KILLED TIMEOUT`.
3. A wrong entry is cancelled while it waits, and never reaches the ledger.
4. The server is killed with `kill -9` while a salary entry runs. The restarted
   server finds the job in `jobs.log` and runs it again, so the salary is posted
   twice. This is the "must not run twice" case from section 4 of the report.
5. The same crash with `post_safe.sh`: the second run sees the id and skips it.

By hand, with a server and a worker already running and the worker started in the
repository root:

```bash
./client 127.0.0.1 5050 submit "sh examples/accounting/post.sh P1 4010 9010 12000000 Goods sold" 10 9
./client 127.0.0.1 5050 submit "sh examples/accounting/balance.sh" 10 5
./client 127.0.0.1 5050 fetch T6-2
```

Keep apostrophes out of the description (write `tolov`, not `to'lov`). The
worker runs the command with `/bin/sh -c`, and an unmatched quote breaks it.

`ledger.csv` is written on the worker's machine and is not committed.
