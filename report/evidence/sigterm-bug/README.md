# SIGTERM freeze: evidence

Machine: macOS (Darwin 25.6.0), Apple clang, port 5050.

- `bad/`: worker built without the fix (`bug.diff`). `session.txt` is the run:
  `sleep 30` submitted, `kill -TERM` on the worker after 1 s, worker still alive
  2 s later, job still RUNNING. `sample.txt` is `sample <worker pid> 1`: the only
  thread sits in `main -> read`. `check.txt`: `tests/check.sh`, row 12 fails.
- `good/`: the same run with the fix restored: worker exits, job is
  `KILLED SIGNAL 9`. `check.txt`: `ALL 13 ROWS PASS` (worker with the
  timeout-grace change).
