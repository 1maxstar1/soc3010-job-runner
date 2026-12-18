#!/bin/sh
# post_safe.sh: like post.sh, but an id that is already in the ledger is skipped.
# A job that runs again after a server crash then cannot post the same entry twice.
cd "$(dirname "$0")" || exit 1
if grep -q "^$1;" ledger.csv 2>/dev/null; then
    echo "skipped $1: already posted"
    exit 0
fi
exec sh post.sh "$@"
