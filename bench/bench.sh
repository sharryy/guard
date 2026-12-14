#!/usr/bin/env bash

set -eu
cd "$(dirname "$0")"

RUNS=${1:-11}
N=35
CSV=results.csv
FLAGS="-std=gnu11 -Wall -Wextra -fno-omit-frame-pointer -fno-optimize-sibling-calls -falign-functions=16"

mkdir -p build
echo "prog,opt,config,run,seconds" > "$CSV"

for t in fib ack qsort; do
  for opt in O0 O2; do
    CFLAGS="$FLAGS -$opt"
    gcc $CFLAGS                         $t.c ../libguard/guard.c -o build/"$t"_none -ldl
    gcc $CFLAGS -DBENCH_FWD             $t.c ../libguard/guard.c -o build/"$t"_fwd  -ldl
    gcc $CFLAGS -DBENCH_BWD             $t.c ../libguard/guard.c -o build/"$t"_bwd  -ldl
    gcc $CFLAGS -DBENCH_FWD -DBENCH_BWD $t.c ../libguard/guard.c -o build/"$t"_both -ldl

    for cfg in none fwd bwd both; do
      for run in $(seq "$RUNS"); do
        echo "$t,$opt,$cfg,$run,$(build/"$t"_"$cfg" "$N" 2>/dev/null)" >> "$CSV"
      done
    done
  done
  echo "wrote bench/$CSV ($t($N), $RUNS runs per config, -O0 and -O2)"
done

awk -f median.awk results.csv 
