# SIGTERM freeze: evidence

Machine: macOS (Darwin 25.6.0), Apple clang, port 5050.

- `bad/` is the worker built without the fix (`bug.diff`). In `session.txt`, `sleep 30`
  is submitted, the worker gets `kill -TERM` after 1 s, and 2 s later the worker is
  still alive and the job is still RUNNING. `sample.txt` is the output of
  `sample <worker pid> 1`: the only thread is stuck in `main -> read`. `check.txt` is a
  `tests/check.sh` run in which row 12 fails.
- `good/` is the same run with the fix back in. The worker exits and the job ends as
  `KILLED SIGNAL 9`. `check.txt` shows `ALL 13 ROWS PASS` (with the timeout-grace
  change in the worker).
