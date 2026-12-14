#!/usr/bin/env bash
# Part 2: compile plain C with gcc/guardcc and check behavior and generated code.
set -u
ulimit -c 0
export PYTHONDONTWRITEBYTECODE=1
P=testcases/plain
GC=("${PYTHON:-python3}" rewriter/guardcc.py)
FLAGS=(-std=gnu11 -Wall -Wextra -Werror -O0 -fno-omit-frame-pointer
       -fno-optimize-sibling-calls -falign-functions=16 -pthread)
HARD=(-fno-stack-protector -no-pie -fcf-protection=none -rdynamic)
BENIGN=${GUARDCC_BENIGN:-"callbacks scopes nested_calls returns robust robust_shared robust_jmps robust_threads"}
ATTACK=${GUARDCC_ATTACK:-"fptr_overwrite fptr_midfunc fork_icall ret_overwrite deep_recursion"}
pass=0; fail=0
ok(){ echo "PASS $1"; pass=$((pass+1)); }
no(){ echo "FAIL $1 : $2"; fail=$((fail+1)); }
TMP=$(mktemp -d)
generated=()
cleanup(){
  rm -rf "$TMP"
  if [ "${#generated[@]}" -gt 0 ]; then rm -f "${generated[@]}"; fi
}
trap cleanup EXIT

if ! "${PYTHON:-python3}" -c 'import tree_sitter, tree_sitter_c' >/dev/null 2>&1; then
  echo "Install rewriter/requirements.txt in your Python environment before running guardcc-test." >&2
  exit 1
fi

track_sources(){
  local source
  for source in "$@"; do
    case "$source" in *.c) generated+=("${source%.c}.guard.c");; esac
  done
}

benign(){
  local name=$1
  shift
  echo "-- benign: $name --"
  track_sources "$@"
  if ! "${GC[@]}" "${FLAGS[@]}" -o "$TMP/${name}_g" "$@" >"$TMP/build.log" 2>&1; then
    no "$name" "guardcc build failed"
    cat "$TMP/build.log"
    return
  fi
  if ! gcc "${FLAGS[@]}" "$@" -ldl -o "$TMP/${name}_p" >"$TMP/build.log" 2>&1; then
    no "$name" "plain build failed"
    cat "$TMP/build.log"
    return
  fi
  timeout 15 "$TMP/${name}_g" >"$TMP/guard.out" 2>"$TMP/guard.err"; local g=$?
  timeout 15 "$TMP/${name}_p" >"$TMP/plain.out" 2>"$TMP/plain.err"; local p=$?
  if [ "$g" -ne 0 ] || [ "$p" -ne 0 ]; then
    no "$name" "guarded exit $g, plain exit $p"
    cat "$TMP/guard.err" "$TMP/plain.err"
  elif [ "$name" = robust_threads ]; then
    # Threads print in scheduling order: compare the lines, not their order.
    if cmp -s <(sort "$TMP/guard.out") <(sort "$TMP/plain.out"); then
      ok "$name (same output lines, warning-free builds)"
    else
      no "$name" "output differs"
      diff -u "$TMP/plain.out" "$TMP/guard.out"
    fi
  elif ! cmp -s "$TMP/guard.out" "$TMP/plain.out"; then
    no "$name" "output differs"
    diff -u "$TMP/plain.out" "$TMP/guard.out"
  else
    ok "$name (identical output, warning-free builds)"
  fi
}

for name in $BENIGN; do
  benign "$name" "$P/$name.c"
done
benign multi_tu testcases/multi_tu.c testcases/multi_tu_ops.c

# The assignment explicitly asks for a grep check of every callee form.
echo "-- grep: callbacks instrumentation --"
GCF=$P/callbacks.guard.c
gok=1
for pattern in 'GUARD_ICALL(fp)' 'GUARD_ICALL(o.fn)' \
               'GUARD_ICALL(table[1])' 'GUARD_ICALL(pick(0))'; do
  grep -qF "$pattern" "$GCF" || { gok=0; echo "  missing wrap: $pattern"; }
done
# (*fp)(x) and s->cb(x) forms live in nested_calls.
for pattern in 'GUARD_ICALL((*pointer))' 'GUARD_ICALL(object_pointer->callback)'; do
  grep -qF "$pattern" "$P/nested_calls.guard.c" || { gok=0; echo "  missing wrap: $pattern"; }
done
for pattern in 'GUARD_ICALL(add)' 'GUARD_ICALL(printf)' 'GUARD_ICALL(pick)'; do
  if grep -qF "$pattern" "$GCF"; then gok=0; echo "  direct call wrapped: $pattern"; fi
done
if [ "$gok" -eq 1 ]; then ok "grep (all callee forms, direct calls preserved)"
else no "callbacks instrumentation" "see above"; fi

# Hiding a function name with a variable must not authorize that function.
if grep -qF 'guard_register((void *)other);' "$P/scopes.guard.c" \
   && ! grep -qE 'guard_register\(\(void \*\)(action|later)\);' "$P/scopes.guard.c"; then
  ok "scope-aware registration (shadowed variables are not functions)"
else no "scope-aware registration" "direct-only functions were registered or other is missing"; fi

if grep -qF 'guard_seal(); GUARD_ENTER();' "$GCF" \
   && grep -qF 'GUARD_RETURN(0);' "$P/returns.guard.c"; then
  ok "main (seal first, implicit return protected)"
else no "main instrumentation" "missing seal or protected implicit return"; fi

# Build success and SIGABRT are required; a compile error or SIGSEGV is a failure.
for name in $ATTACK; do
  echo "-- attack: $name --"
  track_sources "$P/$name.c"
  if ! gcc "${FLAGS[@]}" "${HARD[@]}" "$P/$name.c" -ldl \
       -o "$TMP/${name}_p" >"$TMP/build.log" 2>&1 \
     || ! "${GC[@]}" "${FLAGS[@]}" "${HARD[@]}" "$P/$name.c" \
       -o "$TMP/${name}_g" >>"$TMP/build.log" 2>&1; then
    no "$name" "build failed"
    cat "$TMP/build.log"
    continue
  fi
  timeout 15 "$TMP/${name}_p" >"$TMP/plain.out" 2>"$TMP/plain.err"; p=$?
  timeout 15 "$TMP/${name}_g" >"$TMP/guard.out" 2>"$TMP/guard.err"; g=$?
  # deep_recursion is not a hijack: without Guard it just overflows the native
  # stack (SIGSEGV, undefined behaviour); only the guarded behaviour is checked.
  if [ "$name" != deep_recursion ] && [ "$p" -ne 42 ]; then
    no "$name" "plain exit $p, expected 42 (hijack)"
  elif [ "$g" -ne 134 ] || ! grep -q '^guard:' "$TMP/guard.err"; then
    no "$name" "guarded exit $g, expected SIGABRT and a Guard diagnostic"
    cat "$TMP/guard.err"
  elif [ "$name" = deep_recursion ] && ! grep -q 'shadow stack overflow' "$TMP/guard.err"; then
    no "$name" "wrong violation"
  else
    ok "$name (guardcc detects the attack)"
  fi
done

echo "-----"
echo "$pass passed, $fail failed"
[ "$fail" -eq 0 ]
