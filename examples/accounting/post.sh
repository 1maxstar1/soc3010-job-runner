#!/bin/sh
# post.sh <id> <debit> <credit> <amount> <description>
# Adds one entry to ledger.csv in this folder: id;debit;credit;amount;description
cd "$(dirname "$0")" || exit 1
[ $# -ge 5 ] || { echo "usage: post.sh <id> <debit> <credit> <amount> <description>" >&2; exit 2; }
id=$1; dt=$2; kt=$3; sum=$4; shift 4
echo "$id;$dt;$kt;$sum;$*" >> ledger.csv
echo "posted $id: Dt $dt  Kt $kt  $sum so'm  ($*)"
