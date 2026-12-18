#!/bin/sh
# balance.sh: debit and credit turnover per account, and the check that they match.
cd "$(dirname "$0")" || exit 1
[ -f ledger.csv ] || { echo "the ledger is empty"; exit 0; }
awk -F';' '{ d[$2] += $4; k[$3] += $4; a[$2] = 1; a[$3] = 1; td += $4; tk += $4 }
END {
    printf "%-7s %12s %12s\n", "Account", "Debit", "Credit"
    for (x in a) printf "%-7s %12d %12d\n", x, d[x], k[x] | "sort"
    close("sort")
    printf "%-7s %12d %12d  %s\n", "Total", td, tk, (td == tk ? "balanced" : "NOT BALANCED")
}' ledger.csv
