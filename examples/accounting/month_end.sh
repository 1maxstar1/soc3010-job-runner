#!/bin/sh
# month_end.sh: a slow job standing in for a month-end report.
cd "$(dirname "$0")" || exit 1
sleep "${1:-6}"
n=0
[ -f ledger.csv ] && n=$(wc -l < ledger.csv | tr -d ' ')
echo "Month-end report: $n entries in the ledger"
