#!/bin/bash
# examples/accounting/demo.sh - the job runner on a small accounting day.
# Everything on 127.0.0.1, one worker with K=1. Run `make` in the root first.
#
#   bash examples/accounting/demo.sh            port 5050
#   PORT=5060 bash examples/accounting/demo.sh  another port
#
# The server runs in a temporary folder, so it never touches the root's jobs.log.
# The ledger is examples/accounting/ledger.csv; it is emptied at the start.

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT" || exit 1
PORT=${PORT:-5050}
A=examples/accounting
C="./client 127.0.0.1 $PORT"
TMP=$(mktemp -d)
FAILS=0
S=""; W=""

check() {   # check <what> <wanted> <got>
    if [ "$2" = "$3" ]; then echo "   ok: $1"
    else echo "   WRONG: $1: wanted '$2', got '$3'"; FAILS=$((FAILS + 1)); fi
}
start() {   # a fresh server (in $TMP) and one worker
    (cd "$TMP" && exec "$ROOT/server" "$PORT") >> "$TMP/server.log" 2>&1 & S=$!
    ./worker 127.0.0.1 "$PORT" 1 >> "$TMP/worker.log" 2>&1 & W=$!
    sleep 1
}
stop() { kill -TERM $W $S 2>/dev/null; wait $W $S 2>/dev/null; }
show() { echo "\$ client $*"; $C "$@"; }
trap 'kill -9 $S $W 2>/dev/null; rm -rf "$TMP"' EXIT

[ -x ./server ] && [ -x ./worker ] && [ -x ./client ] || { echo "run make first"; exit 1; }
rm -f $A/ledger.csv
start

echo "== 1. Urgent entries overtake a slow report =="
show submit "sleep 2" 10 0                                                   # T6-1, keeps the worker busy
show submit "sh $A/month_end.sh" 30 0                                        # T6-2
show submit "sh $A/post.sh P1 4010 9010 12000000 Goods sold" 10 9            # T6-3
show submit "sh $A/post.sh P2 5110 4010 12000000 Customer paid" 10 9         # T6-4
show submit "sh $A/post.sh P3 6710 5110 4500000 Salary paid to Ali" 10 9     # T6-5
show submit "sh $A/post.sh P4 6010 5110 3000000 Supplier paid" 10 9          # T6-6
show submit "sh $A/balance.sh" 10 5                                          # T6-7
sleep 12
echo "order the server sent them in:"
grep -o 'sent T6-[0-9]*' "$TMP/server.log" | sed 's/^/   /'
check "the report ran last" "sent T6-2" "$(grep -o 'sent T6-[0-9]*' "$TMP/server.log" | tail -1)"
show fetch T6-7
check "debit equals credit" "balanced" "$($C fetch T6-7 | tail -1 | awk '{print $NF}')"
show fetch T6-2

echo; echo "== 2. A report that hangs is stopped at its time limit =="
show submit "sleep 100" 3 5                                                  # T6-8
sleep 5
show status T6-8
check "the hung report" "T6-8 KILLED TIMEOUT" "$($C status T6-8)"

echo; echo "== 3. A wrong entry is cancelled before it reaches the ledger =="
show submit "sh $A/month_end.sh 3" 30 0                                      # T6-9
show submit "sh $A/post.sh P5 5010 9010 999999999 Wrong amount" 10 0         # T6-10
show cancel T6-10
sleep 4
check "P5 in the ledger" "0" "$(grep -c '^P5;' $A/ledger.csv)"
stop

crash() {   # crash <post script> <id>: kill -9 the server while the entry's job runs
    rm -f "$TMP/jobs.log"; rm -rf "$TMP/out"
    start
    show submit "sh $A/slow_post.sh $1 $2 6710 5110 4500000 Salary paid to Ali" 20 9
    sleep 1.5
    echo "\$ kill -9 <server>"; kill -9 $S; wait $S $W 2>/dev/null
    start
    grep recovered "$TMP/server.log" | tail -1 | sed 's/^/   /'
    sleep 6
    show status T6-1
    show fetch T6-1
    stop
}

echo; echo "== 4. kill -9 in the middle of a salary entry, plain post.sh =="
crash post.sh P6
check "P6 in the ledger (posted twice)" "2" "$(grep -c '^P6;' $A/ledger.csv)"

echo; echo "== 5. The same crash with post_safe.sh, which checks the id first =="
crash post_safe.sh P7
check "P7 in the ledger" "1" "$(grep -c '^P7;' $A/ledger.csv)"

echo; echo "ledger.csv:"; sed 's/^/   /' $A/ledger.csv
echo
if [ $FAILS -eq 0 ]; then echo "ACCOUNTING DEMO OK"; else echo "$FAILS CHECKS WRONG"; fi
exit $FAILS
