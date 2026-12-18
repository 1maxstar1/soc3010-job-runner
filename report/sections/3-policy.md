## 3. The policy and a trace that proves it

**Priority with aging.** The QUEUED job with the highest *effective* priority runs first:
its own priority (0–9, default 0) plus 1 for every 5 seconds it has waited, at most 9
(`effective_prio` and `pick_next` in `src/server.c`). Equal effective priority goes to the
oldest job, so without priorities the policy is FIFO, and no job can wait forever.

A real run with one worker, K=1 (`report/evidence/policy/trace.txt`). We submitted T6-1
(`sleep 4`, priority 2), then T6-2 (`echo low`, priority 0), then a priority-2 `sleep 4`
every four seconds (T6-3, T6-4, T6-5). The server printed:

```
[13:56:23] server: sent T6-1 to worker 1 (priority 2, waited 0s, effective 2)
[13:56:27] server: sent T6-3 to worker 1 (priority 2, waited 2s, effective 2)
[13:56:31] server: sent T6-4 to worker 1 (priority 2, waited 2s, effective 2)
[13:56:35] server: sent T6-2 to worker 1 (priority 0, waited 12s, effective 2)
[13:56:35] server: sent T6-5 to worker 1 (priority 2, waited 2s, effective 2)
```

**Priority:** T6-3 and T6-4 arrived after T6-2 and still ran before it. **Aging:** after
12 s, T6-2 had effective priority 0 + 12/5 = 2, the same as the newcomer T6-5; the tie
went to the older job, so T6-2 ran first. Without aging, a steady stream of priority-2
jobs would have starved T6-2 for as long as the stream lasted.
