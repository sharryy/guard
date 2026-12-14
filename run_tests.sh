#!/usr/bin/env bash
set -u
B=build
HIJACK=42
pass=0; fail=0
ok(){ echo "PASS $1"; pass=$((pass+1)); }
no(){ echo "FAIL $1 : $2"; fail=$((fail+1)); }

# --- benign ---
for t in callbacks api_demo constructor_sequence robust robust_shared robust_threads robust_jmps; do
  echo "-- Running test $t --"
  if out=$("$B/$t" 2>/dev/null); then ok "$t (benign)"
  else no "$t (benign)" "exited $?"; fi
done

# --- must abort tests ---
for t in abort_register_after_seal abort_invalid_registration deep_recursion abort_stale_jmp fine_grained; do
	echo "-- Running test $t --";
	{ "$B/$t"; } > /dev/null 2>&1; p=$?
	if [ "$p" -eq 134 ]; then ok "$t (must-abort)"; else no "$t" "exited $p, expected 134"; fi
done

# --- attacks ---
#for t in fptr_overwrite ret_overwrite; do
for t in fptr_overwrite fptr_midfunc fork_icall ret_overwrite; do
  echo "-- Running test $t --"
  #"$B/$t.plain" >/dev/null 2>&1; p=$?
  #"$B/$t.guard" >/dev/null 2>&1; g=$?
  "$B/$t.plain"; p=$?
  "$B/$t.guard"; g=$?
  if [ "$p" -ne "$HIJACK" ]; then no "$t" "plain did not hijack (exit $p); implement nothing yet? expected $HIJACK"
  elif [ "$g" -eq "$HIJACK" ] || [ "$g" -eq 0 ]; then no "$t" "guarded was NOT blocked (exit $g)"
  else ok "$t (plain hijacks, guarded blocks)"; fi
done

# --- bypasses: documented limitations, must hijack in both builds ---
for t in bypass bypass2; do
  echo "-- Running test $t --"
  "$B/$t.plain"; p=$?
  "$B/$t.guard"; g=$?
  if [ "$p" -eq "$HIJACK" ] && [ "$g" -eq "$HIJACK" ]; then ok "$t (hijacks plain and guarded: known bypass)"
  else no "$t" "expected both builds to hijack (plain $p, guarded $g)"; fi
done

echo "-----"
echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
