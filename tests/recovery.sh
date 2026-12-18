#!/usr/bin/env bash
# tests/recovery.sh - tests for the journal beyond row 13 of check.sh.
#
#   bash tests/recovery.sh            port 5050
#   PORT=5060 bash tests/recovery.sh  another port
#
# Case 1, torn last line: the server dies while writing a line; at restart the
#         half line is ignored and cut off, and ids continue.
# Case 2, nothing queued is lost: the server dies with jobs waiting in the
#         queue and one running; after a restart every job ends DONE 0 once.
#
# Prints RECOVERY OK, or which check failed. Exit code: number of failed checks.
# Run from anywhere; it works in the repository root, on Ubuntu and macOS.

cd "$(dirname "$0")/.." || exit 99
PORT=${PORT:-5050}
C="./client 127.0.0.1 $PORT"
LOGS=$(mktemp -d)
FAILED=0
SERVER=""
WORKER=""

say()  { printf '%s\n' "$*"; }
ok()   { say "ok    $*"; }
bad()  { say "FAIL  $*"; FAILED=$((FAILED + 1)); }

first_line() { "$@" 2>/dev/null | head -n 1; }
alive()      { kill -0 "$1" 2>/dev/null; }
id_number()  { printf '%s\n' "${1##*-}"; }          # T6-12 -> 12

wait_gone() {           # wait_gone <pid> <seconds>
    local i
    for ((i = 0; i < $2 * 10; i++)); do
        alive "$1" || return 0
        sleep 0.1
    done
    return 1
}

wait_state() {          # wait_state <id> <state> <seconds>
    local i
    for ((i = 0; i < $3 * 10; i++)); do
        [ "$(first_line $C status "$1")" = "$1 $2" ] && return 0
        sleep 0.1
    done
    return 1
}

start_server() { ./server "$PORT" >>"$LOGS/server.out" 2>&1 & SERVER=$!; sleep 0.3; }
start_worker() { ./worker 127.0.0.1 "$PORT" "${1:-1}" >>"$LOGS/worker.out" 2>&1 & WORKER=$!; sleep 0.3; }

kill9_server() { kill -9 "$SERVER" 2>/dev/null; wait "$SERVER" 2>/dev/null; }
stop_worker()  { kill -TERM "$WORKER" 2>/dev/null; wait_gone "$WORKER" 5; }

cleanup() {
    [ -n "$WORKER" ] && kill -TERM "$WORKER" 2>/dev/null
    [ -n "$SERVER" ] && kill -TERM "$SERVER" 2>/dev/null
    wait 2>/dev/null
}
trap cleanup EXIT

if [ ! -x ./server ] || [ ! -x ./worker ] || [ ! -x ./client ]; then
    say "build first: make"
    exit 99
fi
if ./client 127.0.0.1 "$PORT" status T0-0 >/dev/null 2>&1; then
    say "something already listens on port $PORT: stop it, or use PORT=..."
    exit 99
fi

# ---- case 1: torn last line -------------------------------------------------
say "case 1: torn last line"
rm -f jobs.log
start_server
start_worker 1
A=$(first_line $C submit "echo torn" 10)
if wait_state "$A" "DONE 0" 5; then ok "$A ran to DONE 0"; else bad "$A did not reach DONE 0"; fi
kill9_server
stop_worker                                      # it exits when its server is gone
printf 'STATE %s RUN' "$A" >>jobs.log           # the half line a dying server left
say "      jobs.log now ends with: $(tail -n 1 jobs.log)   (no newline)"
start_server
start_worker 1

got=$(first_line $C status "$A")
if [ "$got" = "$A DONE 0" ]; then ok "status after restart: $got (torn line ignored)"
else bad "status after restart: wanted '$A DONE 0', got '$got'"; fi

last=$(tail -c 1 jobs.log | od -An -tx1 | tr -d ' \n')
if [ "$last" = 0a ]; then ok "jobs.log ends with a newline again (torn line cut)"
else bad "jobs.log ends with '$last', not a newline"; fi

if grep -q "RUN\$" jobs.log; then bad "the torn line is still in jobs.log"
else ok "no torn line left in jobs.log"; fi

B=$(first_line $C submit "echo next" 10)
if [ "$(id_number "$B")" = "$(( $(id_number "$A") + 1 ))" ]; then ok "next submit got the next id: $A -> $B"
else bad "next submit got '$B' after '$A'"; fi
wait_state "$B" "DONE 0" 5 || bad "$B did not reach DONE 0"
stop_worker
kill -TERM "$SERVER" 2>/dev/null; wait_gone "$SERVER" 3

# ---- case 2: nothing queued is lost -----------------------------------------
say ""
say "case 2: nothing queued is lost"
rm -f jobs.log
start_server
start_worker 1                                   # K=1: one job at a time
S=$(first_line $C submit "sleep 3" 20)
IDS=()
for w in one two three four five; do
    IDS+=("$(first_line $C submit "echo $w" 10)")
done
sleep 1
say "      submitted $S (sleep 3) and ${IDS[*]} (echo); killing the server"
kill9_server
stop_worker
start_server
start_worker 1

if wait_state "$S" "DONE 0" 15; then ok "$S (sleep 3) DONE 0"; else bad "$S: $(first_line $C status "$S")"; fi
i=0
for w in one two three four five; do
    id=${IDS[$i]}
    if wait_state "$id" "DONE 0" 10; then
        out=$(first_line $C fetch "$id")
        if [ "$out" = "$w" ]; then ok "$id DONE 0, fetch gives '$out'"
        else bad "$id fetch: wanted '$w', got '$out'"; fi
    else
        bad "$id: $(first_line $C status "$id")"
    fi
    i=$((i + 1))
done

dups=$(grep '^SUBMIT ' jobs.log | awk '{print $2}' | sort | uniq -d)
if [ -z "$dups" ]; then ok "every id appears once in the SUBMIT lines ($(grep -c '^SUBMIT ' jobs.log) lines)"
else bad "ids submitted twice: $dups"; fi

say ""
if [ "$FAILED" = 0 ]; then say "RECOVERY OK"; else say "RECOVERY FAILED: $FAILED check(s)"; fi
say "logs of this run: $LOGS"
exit "$FAILED"
