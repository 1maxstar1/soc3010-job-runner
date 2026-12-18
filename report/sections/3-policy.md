## 3. The policy and a trace that proves it

Our policy is priority with aging. The QUEUED job with the highest effective priority
runs first. Effective priority is the job's own priority (0–9, default 0) plus 1 for
every 5 seconds it has waited, up to 9 (`effective_prio` and `pick_next` in
`src/server.c`). On a tie the older job wins, so without priorities the policy is FIFO,
and every job's priority keeps rising until it runs.

This is a real run with one worker, K=1 (`report/evidence/policy/trace.txt`). We
submitted T6-1 (`sleep 4`, priority 2), then T6-2 (`echo low`, priority 0), then a
priority-2 `sleep 4` every four seconds (T6-3, T6-4, T6-5). The server printed:

```
[13:56:23] server: sent T6-1 to worker 1 (priority 2, waited 0s, effective 2)
[13:56:27] server: sent T6-3 to worker 1 (priority 2, waited 2s, effective 2)
[13:56:31] server: sent T6-4 to worker 1 (priority 2, waited 2s, effective 2)
[13:56:35] server: sent T6-2 to worker 1 (priority 0, waited 12s, effective 2)
[13:56:35] server: sent T6-5 to worker 1 (priority 2, waited 2s, effective 2)
```

T6-3 and T6-4 were submitted after T6-2 and still ran before it: that is the priority.
After 12 s of waiting, T6-2's effective priority was 0 + 12/5 = 2, equal to the newer
T6-5. The tie went to the older job, so T6-2 ran first: that is the aging. Without aging,
a steady stream of priority-2 jobs would have kept T6-2 waiting for as long as the
stream lasted.
