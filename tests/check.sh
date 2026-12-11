#!/usr/bin/env bash
# tests/check.sh - runs rows 1 to 13 of the specification (Details 1 §5.4 and
# Details 2 §4), unattended, everything on 127.0.0.1, from the repository root.
#
#   bash tests/check.sh            port 5000, as in the specification
#   PORT=5050 bash tests/check.sh  another port
#
# Each row prints PASS or FAIL. The exit code is the number of failed rows.
# Works on Ubuntu (the real target) and on macOS (for development).

cd "$(dirname "$0")/.." || exit 99
PORT=${PORT:-5000}
C="./client 127.0.0.1 $PORT"
LOGS=$(mktemp -d)
FAILED=0
SERVER=""
WORKER=""

say()  { printf '%s\n' "$*"; }
pass() { say "PASS  row $1: $2"; }
fail() { say "FAIL  row $1: $2"; FAILED=$((FAILED + 1)); }

# expect <row> <what> <wanted first line> <wanted exit code> <command...>
expect() {
    local row=$1 what=$2 want=$3 want_rc=$4 got rc
    shift 4
    "$@" >"$LOGS/expect.out" 2>/dev/null    # run it once: cancel twice differs
    rc=$?
    got=$(head -n 1 "$LOGS/expect.out")
    if [ "$got" = "$want" ] && [ "$rc" = "$want_rc" ]; then
        return 0
    fi
    say "      row $row, $what: wanted '$want' (exit $want_rc), got '$got' (exit $rc)"
    return 1
}

first_line() { "$@" 2>/dev/null | head -n 1; }

alive() { kill -0 "$1" 2>/dev/null; }

# wait_gone <pid> <seconds>: 0 if the process ended in time
wait_gone() {
    local i
    for ((i = 0; i < $2 * 10; i++)); do
        alive "$1" || return 0
        sleep 0.1
    done
    return 1
}

# wait_state <id> <state> <seconds>: 0 if status shows it in time
wait_state() {
    local i
    for ((i = 0; i < $3 * 10; i++)); do
        [ "$(first_line $C status "$1")" = "$1 $2" ] && return 0
        sleep 0.1
    done
    return 1
}

count_fds() {
    if [ -d /proc/$1/fd ]; then ls /proc/$1/fd | wc -l
    else lsof -p "$1" 2>/dev/null | wc -l
    fi
}

children() {        # pid ppid stat comm of every child of $1
    if ps --version >/dev/null 2>&1; then ps -o pid,ppid,stat,comm --ppid "$1" | tail -n +2
    else ps -A -o pid,ppid,stat,comm | awk -v p="$1" '$2 == p'
    fi
}

count_procs() { pgrep -xf "$1" | wc -l | tr -d ' '; }

start_server() { ./server "$PORT" >>"$LOGS/server.out" 2>&1 & SERVER=$!; sleep 0.3; }
start_worker() { ./worker 127.0.0.1 "$PORT" "${1:-1}" >>"$LOGS/worker.out" 2>&1 & WORKER=$!; sleep 0.3; }

cleanup() {
    [ -n "$WORKER" ] && kill -TERM "$WORKER" 2>/dev/null
    [ -n "$SERVER" ] && kill -TERM "$SERVER" 2>/dev/null
    sleep 0.5
    say "logs of this run: $LOGS"
}
trap cleanup EXIT

rm -rf jobs.log out

# ---- row 1 ------------------------------------------------------------------
if make >/dev/null 2>&1 && [ -x server ] && [ -x worker ] && [ -x client ]; then
    start_server
    start_worker 1
    for ((i = 0; i < 30; i++)); do       # a first start can take a moment
        grep -qx "worker: connected to 127.0.0.1:$PORT, K=1" "$LOGS/worker.out" && break
        sleep 0.1
    done
    if grep -qx "server: listening on port $PORT" "$LOGS/server.out" &&
       grep -qx "worker: connected to 127.0.0.1:$PORT, K=1" "$LOGS/worker.out"; then
        pass 1 "build, both start lines printed"
    else
        fail 1 "start lines missing"
    fi
else
    fail 1 "make did not produce server, worker and client"
    exit 1
fi

# ---- row 2 ------------------------------------------------------------------
A=$(first_line $C submit "echo hello" 10)
sleep 2
if [ -n "$A" ] && expect 2 status "$A DONE 0" 0 $C status "$A" &&
   expect 2 fetch "hello" 0 $C fetch "$A"; then
    pass 2 "echo hello: $A DONE 0, output hello"
else
    fail 2 "echo hello"
fi
PREFIX=${A%-*}              # T12 for team 12

# ---- row 3 ------------------------------------------------------------------
if [ "$(uname)" = Linux ]; then LS_CODE=2; else LS_CODE=1; fi   # ls exits 1 on macOS
B=$(first_line $C submit "exit 3" 10)
D=$(first_line $C submit "ls /nonexistent" 10)
wait_state "$D" "DONE $LS_CODE" 4
if expect 3 "exit 3" "$B DONE 3" 0 $C status "$B" &&
   expect 3 "ls" "$D DONE $LS_CODE" 0 $C status "$D" &&
   $C fetch "$D" 2>/dev/null | grep -q "No such file"; then
    pass 3 "exit codes and stderr captured"
else
    fail 3 "exit codes or captured output"
fi

# ---- row 4 ------------------------------------------------------------------
T=$(first_line $C submit "sleep 100" 2)
sleep 4
if expect 4 status "$T KILLED TIMEOUT" 0 $C status "$T" && [ "$(count_procs "sleep 100")" = 0 ]; then
    pass 4 "timeout kills the whole job"
else
    fail 4 "timeout (pgrep sleep 100: $(count_procs "sleep 100"))"
fi

# ---- row 5 ------------------------------------------------------------------
X=$(first_line $C submit "sleep 30" 60)
sleep 1
if expect 5 status "$X RUNNING" 0 $C status "$X" &&
   expect 5 cancel "$X CANCELLED" 0 $C cancel "$X" &&
   expect 5 "status after cancel" "$X CANCELLED" 0 $C status "$X" &&
   [ "$(count_procs "sleep 30")" = 0 ]; then
    pass 5 "cancel of a running job"
else
    fail 5 "cancel (pgrep sleep 30: $(count_procs "sleep 30"))"
fi

# ---- row 6 ------------------------------------------------------------------
S1=$(first_line $C submit "sleep 3" 10)
S2=$(first_line $C submit "sleep 3" 10)
S3=$(first_line $C submit "sleep 3" 10)
MAX=0
OK6=no
for ((i = 0; i < 24; i++)); do
    n=$(count_procs "sleep 3")
    [ "$n" -gt "$MAX" ] && MAX=$n
    if [ "$(first_line $C status "$S1")" = "$S1 DONE 0" ] &&
       [ "$(first_line $C status "$S2")" = "$S2 DONE 0" ] &&
       [ "$(first_line $C status "$S3")" = "$S3 DONE 0" ]; then
        OK6=yes
        break
    fi
    sleep 0.5
done
if [ "$OK6" = yes ] && [ "$MAX" -le 1 ]; then
    pass 6 "K=1 respected (at most $MAX running), all three DONE 0"
else
    fail 6 "K=1: at most $MAX running, all done: $OK6"
fi

# ---- row 7 ------------------------------------------------------------------
rm -f "$LOGS"/r7.*
T0=$(date +%s)
PIDS7=""
for i in 1 2 3 4 5 6 7 8; do
    (first_line $C submit "sleep 2" 10 >"$LOGS/r7.$i") &
    PIDS7="$PIDS7 $!"
done
wait $PIDS7               # only the eight clients, not the server and worker
T1=$(date +%s)
IDS=$(cat "$LOGS"/r7.* | sort -u)
NIDS=$(printf '%s\n' "$IDS" | grep -c .)
OK7=yes
for id in $IDS; do
    wait_state "$id" "DONE 0" 25 || OK7=no
done
T2=$(date +%s)
if [ "$NIDS" = 8 ] && [ $((T1 - T0)) -le 2 ] && [ "$OK7" = yes ] && [ $((T2 - T0)) -le 25 ]; then
    pass 7 "8 clients: 8 ids in $((T1 - T0))s, all DONE 0 in $((T2 - T0))s"
else
    fail 7 "8 clients: $NIDS ids in $((T1 - T0))s, all done: $OK7 in $((T2 - T0))s"
fi

# ---- row 8 ------------------------------------------------------------------
(sleep 12 | nc 127.0.0.1 "$PORT" >/dev/null 2>&1) &
NC=$!
sleep 0.5
T0=$(date +%s)
E=$(first_line $C submit "echo x" 10)
T1=$(date +%s)
if [ -n "$E" ] && [ $((T1 - T0)) -le 2 ]; then
    pass 8 "a silent client does not block a submit ($E)"
else
    fail 8 "submit next to a silent client took $((T1 - T0))s"
fi
kill "$NC" 2>/dev/null
pkill -f "nc 127.0.0.1 $PORT" 2>/dev/null

# ---- row 9 ------------------------------------------------------------------
if expect 9 status "$PREFIX-99999 UNKNOWN" 2 $C status "$PREFIX-99999"; then
    pass 9 "unknown id"
else
    fail 9 "unknown id"
fi

# ---- row 10 -----------------------------------------------------------------
sleep 1
if children "$WORKER" | awk '{print $3}' | grep -q Z; then
    fail 10 "zombies under the worker: $(children "$WORKER" | tr '\n' ';')"
else
    pass 10 "no zombie under the worker"
fi

# ---- row 11 -----------------------------------------------------------------
FS1=$(count_fds "$SERVER")
FW1=$(count_fds "$WORKER")
LAST=""
for ((i = 0; i < 100; i++)); do
    LAST=$(first_line $C submit "echo hi" 10)
done
wait_state "$LAST" "DONE 0" 60
sleep 1
FS2=$(count_fds "$SERVER")
FW2=$(count_fds "$WORKER")
if [ "$FS1" = "$FS2" ] && [ "$FW1" = "$FW2" ]; then
    pass 11 "descriptors: server $FS1 -> $FS2, worker $FW1 -> $FW2"
else
    fail 11 "descriptors: server $FS1 -> $FS2, worker $FW1 -> $FW2"
fi

# ---- row 12 -----------------------------------------------------------------
Y=$(first_line $C submit "sleep 30" 60)
sleep 1
kill -TERM "$WORKER"
sleep 2
OK12=yes
expect 12 status "$Y KILLED SIGNAL 9" 0 $C status "$Y" || OK12=no
[ "$(count_procs "sleep 30")" = 0 ] || { OK12=no; say "      row 12: sleep 30 still running"; }
wait_gone "$WORKER" 2 || { OK12=no; say "      row 12: worker still alive"; }
kill -TERM "$SERVER"
wait_gone "$SERVER" 2 || { OK12=no; say "      row 12: server did not exit within 2 s"; }
: >"$LOGS/server2.out"
./server "$PORT" >"$LOGS/server2.out" 2>&1 &
SERVER=$!
sleep 0.5
if grep -q "Address already in use" "$LOGS/server2.out" || ! alive "$SERVER"; then
    OK12=no
    say "      row 12: the new server did not start: $(cat "$LOGS/server2.out")"
fi
WORKER=""
if [ "$OK12" = yes ]; then
    pass 12 "SIGTERM: worker reports KILLED SIGNAL 9, server restarts at once"
else
    fail 12 "SIGTERM handling"
fi
kill -TERM "$SERVER" 2>/dev/null
wait_gone "$SERVER" 2

# ---- row 13 -----------------------------------------------------------------
rm -f jobs.log
start_server
start_worker 1
A=$(first_line $C submit "echo a" 10)
sleep 2
B=$(first_line $C submit "sleep 4" 20)
Cc=$(first_line $C submit "echo c" 10)
sleep 1
kill -9 "$SERVER"
kill -TERM "$WORKER"
wait_gone "$SERVER" 3
wait_gone "$WORKER" 3
start_server
start_worker 1
sleep 12
OK13=yes
expect 13 "status A" "$A DONE 0" 0 $C status "$A" || OK13=no
expect 13 "status B" "$B DONE 0" 0 $C status "$B" || OK13=no
expect 13 "status C" "$Cc DONE 0" 0 $C status "$Cc" || OK13=no
expect 13 "fetch A" "a" 0 $C fetch "$A" || OK13=no
expect 13 "fetch C" "c" 0 $C fetch "$Cc" || OK13=no
Dd=$(first_line $C submit "echo d" 10)
if [ -z "$Dd" ] || [ "$Dd" = "$A" ] || [ "$Dd" = "$B" ] || [ "$Dd" = "$Cc" ]; then
    OK13=no
    say "      row 13: D is '$Dd' (A=$A B=$B C=$Cc)"
fi
if [ "$OK13" = yes ]; then
    pass 13 "kill -9 and restart: $A $B $Cc kept, new id $Dd"
else
    fail 13 "recovery after kill -9"
fi

say ""
if [ "$FAILED" = 0 ]; then say "ALL 13 ROWS PASS"; else say "$FAILED ROW(S) FAILED"; fi
exit "$FAILED"
