#!/usr/bin/env bash
set -u
B=build
HIJACK=42
pass=0; fail=0
ok(){ echo "PASS $1"; pass=$((pass+1)); }
no(){ echo "FAIL $1 : $2"; fail=$((fail+1)); }
 

RUNS=10

echo "=== STARTING BACKWARD EDGE BENCHMARKING TESTS ==="
for t in bench_fibonacci bench_ackermann; do
  echo "-- Running benchmark test $t --"
  sum1=0
  sum2=0
  failed=0

  for ((i = 1; i <= RUNS; i++)); do
    time1=$(/usr/bin/time -f "%e" "$B/$t.plain" 2>&1 > /tmp/out1.txt)
    sum1=$((sum1 + 10#${time1/./}))
  done

  for ((i = 1; i <= RUNS; i++)); do
    time2=$(/usr/bin/time -f "%e" "$B/$t.guard" 2>&1 > /tmp/out2.txt)
    sum2=$((sum2 + 10#${time2/./}))

    diff -q /tmp/out1.txt /tmp/out2.txt > /dev/null
    if [ "$?" -ne 0 ]; then failed=1; fi
  done

  if [ "$failed" -ne 0 ]; then no "$t" "Plain and Guard have different ret values!"; continue
  else ok "$t" "Overhead:"; fi

  t1_int=$((sum1 * 10 / RUNS))
  t2_int=$((sum2 * 10 / RUNS))

  diff_int=$((t2_int - t1_int))

  time1=$(printf "%d.%03d" $((t1_int / 1000)) $((t1_int % 1000)))
  time2=$(printf "%d.%03d" $((t2_int / 1000)) $((t2_int % 1000)))
  diff_sec=$(printf "%d.%03d" $((diff_int / 1000)) $((diff_int % 1000)))

  overhead_int=$(( (diff_int * 10000) / t1_int ))
  overhead_pct=$(printf "%d.%02d" $((overhead_int / 100)) $((overhead_int % 100)))
  echo "OK | Plain: ${time1}s | Guard: ${time2}s | Diff: +${diff_sec}s | Overhead: ${overhead_pct}%"

done


#echo "=== STARTING FORWARD EDGE BENCHMARKING TESTS ==="
#for t in bench_qsort; do
#  echo "-- Running benchmark test $t --"
#  sum1=0
#  sum2=0
#  failed=0
#
#  for ((i = 1; i <= RUNS; i++)); do
#    time1=$(/usr/bin/time -f "%e" "$B/$t.plain" 2>&1 > /tmp/out1.txt)
#    sum1=$((sum1 + 10#${time1/./}))
#  done
#
#  for ((i = 1; i <= RUNS; i++)); do
#    time2=$(/usr/bin/time -f "%e" "$B/$t.guard" 2>&1 > /tmp/out2.txt)
#    sum2=$((sum2 + 10#${time2/./}))

#    diff -q /tmp/out1.txt /tmp/out2.txt > /dev/null
#    if [ "$?" -ne 0 ]; then failed=1; fi
#  done

#  if [ "$failed" -ne 0 ]; then no "$t" "Plain and Guard have different ret values!"; continue
#  else ok "$t" "Overhead:"; fi

#  t1_int=$((sum1 * 10 / RUNS))
#  t2_int=$((sum2 * 10 / RUNS))

#  diff_int=$((t2_int - t1_int))

#  time1=$(printf "%d.%03d" $((t1_int / 1000)) $((t1_int % 1000)))
#  time2=$(printf "%d.%03d" $((t2_int / 1000)) $((t2_int % 1000)))
#  diff_sec=$(printf "%d.%03d" $((diff_int / 1000)) $((diff_int % 1000)))

#  overhead_int=$(( (diff_int * 10000) / t1_int ))
#  overhead_pct=$(printf "%d.%02d" $((overhead_int / 100)) $((overhead_int % 100)))
#  echo "OK | Plain: ${time1}s | Guard: ${time2}s | Diff: +${diff_sec}s | Overhead: ${overhead_pct}%"

#done