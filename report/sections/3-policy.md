## 3. The policy and a trace that proves it

Our policy is priority with aging: the QUEUED job with the highest effective priority runs
first, and effective priority is its own priority (0–9, default 0) plus 1 for every 5 s it
has waited, at most 9 (`effective_prio`, `pick_next` in `src/server.c`). Ties go to the
older job, so without priorities the policy is FIFO.

A real run of `tests/policy_trace.sh`, one worker with K=1
(`report/evidence/policy/trace.txt`): T6-1 `sleep 4`, then LOW = T6-2 `echo low`
(priority 0), then a priority-5 `sleep 3` every 2 s for 32 s, faster than the worker runs
them:

```
[16:58:59] server: accepted T6-2 (timeout 30, priority 0): echo low
[16:58:59] server: accepted T6-3 (timeout 30, priority 5): sleep 3
[16:59:03] server: sent T6-3 to worker 1 (priority 5, waited 4s, effective 5, 2 still queued)
[16:59:33] server: sent T6-13 to worker 1 (priority 5, waited 14s, effective 7, 6 still queued)
[16:59:36] server: sent T6-14 to worker 1 (priority 5, waited 15s, effective 8, 5 still queued)
[16:59:39] server: sent T6-2 to worker 1 (priority 0, waited 40s, effective 8, 4 still queued)
[16:59:39] server: sent T6-15 to worker 1 (priority 5, waited 16s, effective 8, 3 still queued)
[16:59:48] server: sent T6-18 to worker 1 (priority 5, waited 19s, effective 8, 0 still queued)
```

T6-3 came after T6-2 but ran first: a higher priority overtakes. The priority-5 jobs age
too, so at 16:59:36 T6-2 (0 + 37/5 = 7) still lost to T6-14; at 16:59:39 it reached
0 + 40/5 = 8, tied the newer T6-15, won as the older job, and ran with 4 jobs still queued
instead of starving.
