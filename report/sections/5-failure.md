## 5. One real failure

**What went wrong.** Row 12 of `tests/check.sh` failed: a worker that got SIGTERM while a
job was running did not exit. We reproduced it on macOS by putting the old loop back
(`report/evidence/sigterm-bug/bad/`). We submitted a `sleep 30` job, and one second
later sent the worker `kill -TERM`:

```
[14:37:23] $ client submit "sleep 30" 60  ->  T00-1
[14:37:24] $ kill -TERM 22589
[14:37:26] after 2 s: worker 22589 STILL ALIVE
[14:37:26] $ client status T00-1  ->  T00-1 RUNNING
[14:37:26] $ pgrep -xf 'sleep 30'  ->  22597
```

The worker's log stopped at `worker: started T00-1 (pid 22597, timeout 60s): sleep 30`.
It never printed `SIGTERM, killing running jobs`.

**How the cause was found.** A stack sample of the stuck worker (`sample 22589 1`) showed
its only thread sitting in `main -> read` for the whole second, not in `poll`. The worker
calls a blocking `read` in only one place: reading a line from the server after `poll`
says the server socket is readable. But the server had sent nothing. What happened was
this. SIGTERM arrived while the worker was waiting in `poll`, so `poll` returned -1 with
`errno == EINTR` and did not fill in `revents`. The old loop ignored the error and used
the `revents` left over from the previous turn, when the server's `RUN T00-1` line had
arrived. So the server socket still looked readable, and the worker called `read` on it
and waited for a line that never came. Nobody ever looked at the byte the SIGTERM
handler had written into the self-pipe.

**What was changed.** All `revents` are now cleared before each `poll`, and an
interrupted `poll` just goes round the loop again. The handler's byte in the self-pipe
then wakes the next `poll`, and the worker shuts down:

```c
for (i = 0; i < n; i++)
    p[i].revents = 0;
if (poll(p, (nfds_t)n, wait_ms) < 0) {
    if (errno == EINTR)
        continue;
```

With the fix, the same run ends the way row 12 expects
(`report/evidence/sigterm-bug/good/`): `worker: SIGTERM, killing running jobs`,
`T00-1 finished: SIGNAL 9`, status `T00-1 KILLED SIGNAL 9`, and no `sleep 30` left
running. `tests/check.sh` prints `ALL 13 ROWS PASS`.
