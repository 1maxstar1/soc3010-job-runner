#!/bin/sh
# slow_post.sh <script> <post arguments...>: posts first, then keeps working
# for 4 s. demo.sh kills the server inside those 4 s.
cd "$(dirname "$0")" || exit 1
script=$1; shift
sh "$script" "$@"
sleep 4
