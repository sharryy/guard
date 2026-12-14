#!/usr/bin/env bash

set -eu
cd "$(dirname "$0")"

RUNS=${1:-11}
N=${2:-32}
CSV=results.csv
FLAGS="-std=gnu11 -Wall -Wextra -fno-omit-frame-pointer -fno-optimize-sibling-calls -falign-functions=16"

mkdir -p build
echo "opt,config,run,seconds" > "$CSV"

for opt in O0 O2; do
  CFLAGS="$FLAGS -$opt"
  gcc $CFLAGS                         fib.c ../libguard/guard.c -o build/fib_none -ldl
  gcc $CFLAGS -DBENCH_FWD             fib.c ../libguard/guard.c -o build/fib_fwd  -ldl
  gcc $CFLAGS -DBENCH_BWD             fib.c ../libguard/guard.c -o build/fib_bwd  -ldl
  gcc $CFLAGS -DBENCH_FWD -DBENCH_BWD fib.c ../libguard/guard.c -o build/fib_both -ldl

  for cfg in none fwd bwd both; do
    for run in $(seq "$RUNS"); do
      echo "$opt,$cfg,$run,$(build/fib_$cfg "$N" 2>/dev/null)" >> "$CSV"
    done
  done
done

echo "wrote bench/$CSV (fib($N), $RUNS runs per config, -O0 and -O2)"
