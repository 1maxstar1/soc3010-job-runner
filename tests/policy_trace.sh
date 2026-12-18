#!/usr/bin/env bash
# tests/policy_trace.sh - a real run that shows the policy (priority with aging)
# at work, for section 3 of the report. One worker, K=1, all on 127.0.0.1.
#
#   bash tests/policy_trace.sh            port 5050
#   PORT=5060 bash tests/policy_trace.sh  another port
#
# The scenario:
#   1. a blocker, "sleep 4" with priority 0, so that a queue can build up;
#   2. LOW, "echo low" with priority 0;
#   3. for 32 seconds, "sleep 3" with priority 5 every 2 seconds. They arrive
#      faster than one worker finishes them, so the queue never empties.
# Under plain priority LOW would wait until the stream ends. With aging, every
# waiting job gains 1 for each 5 s it waits, LOW too. Once LOW's effective
# priority is no lower than that of every waiting priority-5 job, LOW wins the
# tie as the oldest job and runs while priority-5 jobs are still waiting.
#
# Writes the server's "accepted" and "sent" lines to
# report/evidence/policy/trace.txt, then checks the expectation itself:
# LOW was sent after at least one priority-5 job and before the last one.
# Prints POLICY TRACE OK (exit 0) or what went wrong (exit 1).

cd "$(dirname "$0")/.." || exit 99
PORT=${PORT:-5050}
C="./client 127.0.0.1 $PORT"
OUT=report/evidence/policy/trace.txt
LOGS=$(mktemp -d)
SERVER=""
WORKER=""

say() { printf '%s\n' "$*"; }

# Every line the server prints, with the time it was printed.
stamp() {
    local line
    while IFS= read -r line; do
        printf '[%s] %s\n' "$(date +%H:%M:%S)" "$line"
    done
}

cleanup() {
    [ -n "$WORKER" ] && kill -TERM "$WORKER" 2>/dev/null
    [ -n "$SERVER" ] && kill -TERM "$SERVER" 2>/dev/null
}
trap cleanup EXIT

# submit <command> <priority>: prints the new id, or nothing
submit() { $C submit "$1" 30 "$2" 2>/dev/null | head -n 1; }

fail() {
    say "POLICY TRACE FAILED: $*"
    say "server log: $LOGS/server.log"
    exit 1
}

make >/dev/null 2>&1 || fail "make did not build the programs"

# 1. a clean start: no old jobs, then the server and one worker with K=1
rm -rf jobs.log out
./server "$PORT" > >(stamp >"$LOGS/server.log") 2>&1 &
SERVER=$!
sleep 0.5
./worker 127.0.0.1 "$PORT" 1 >"$LOGS/worker.log" 2>&1 &
WORKER=$!
sleep 0.5
grep -q "worker 1 connected, K=1" "$LOGS/server.log" ||
    fail "the server or the worker did not start: $(cat "$LOGS/server.log" "$LOGS/worker.log")"

# 2. the blocker and 3. LOW
BLOCKER=$(submit "sleep 4" 0)
LOW=$(submit "echo low" 0)
[ -n "$BLOCKER" ] && [ -n "$LOW" ] || fail "submit did not return an id"
say "submitted $BLOCKER: sleep 4, priority 0 (the blocker)"
say "submitted $LOW: echo low, priority 0 (LOW)"

# 4. the stream: sleep 3 with priority 5 every 2 seconds for 32 seconds
HIGH=""
for ((i = 0; i < 16; i++)); do
    id=$(submit "sleep 3" 5)
    [ -n "$id" ] || fail "submit did not return an id"
    HIGH="$HIGH $id"
    say "submitted $id: sleep 3, priority 5"
    sleep 2
done
set -- $HIGH
FIRST_HIGH=$1
LAST_HIGH=${!#}

# 5. wait until every job has finished (at most 90 s)
say "waiting for all jobs to finish..."
LEFT="$BLOCKER $LOW $HIGH"
for ((t = 0; t < 90 && ${#LEFT} > 0; t++)); do
    still=""
    for id in $LEFT; do
        case $($C status "$id" 2>/dev/null) in
            "$id DONE "*) ;;
            *) still="$still $id" ;;
        esac
    done
    LEFT=${still# }
    [ -n "$LEFT" ] && sleep 1
done
[ -z "$LEFT" ] || fail "not finished after 90 s: $LEFT"

# 6. stop both programs, keep the server's accepted and sent lines
kill -TERM "$WORKER"
sleep 0.5
kill -TERM "$SERVER"
wait "$SERVER" 2>/dev/null
WORKER=""
SERVER=""
sleep 0.3                                  # let stamp write the last lines

mkdir -p "$(dirname "$OUT")"
{
    say "# Policy trace: priority with aging, one worker with K=1."
    say "# Made by: PORT=$PORT bash tests/policy_trace.sh"
    say "# $BLOCKER: sleep 4, priority 0 (blocker).  $LOW: echo low, priority 0 (LOW)."
    say "# $FIRST_HIGH to $LAST_HIGH: sleep 3, priority 5, one every 2 s."
    say "# The server's accepted and sent lines:"
    grep -E 'server: (accepted|sent) ' "$LOGS/server.log"
} >"$OUT"
say "trace written to $OUT"

# 7. check: LOW after at least one priority-5 job, and before the last one
SENT=$(grep 'server: sent ' "$LOGS/server.log" | sed 's/.*server: sent \([^ ]*\) .*/\1/')
pos() { printf '%s\n' "$SENT" | grep -nx "$1" | cut -d: -f1; }

P_LOW=$(pos "$LOW")
[ -n "$P_LOW" ] || fail "LOW ($LOW) was never sent"
BEFORE=0
AFTER=0
for id in $HIGH; do
    p=$(pos "$id")
    [ -n "$p" ] || fail "$id was never sent"
    if [ "$p" -lt "$P_LOW" ]; then BEFORE=$((BEFORE + 1)); else AFTER=$((AFTER + 1)); fi
done

say ""
grep "server: sent $LOW " "$LOGS/server.log"
say "LOW ($LOW) ran after $BEFORE priority-5 jobs and before the other $AFTER."
if [ "$BEFORE" -ge 1 ] && [ "$AFTER" -ge 1 ]; then
    say "POLICY TRACE OK"
    exit 0
fi
[ "$BEFORE" -ge 1 ] || fail "LOW ran before every priority-5 job: no priority"
fail "LOW ran after every priority-5 job: no aging, LOW starved"
