#!/usr/bin/env python3
import os
import subprocess
import sys
import tempfile

from guardlib import Rewrite, Source


def instrument(code: bytes, known_functions=()) -> bytes:
    src = Source(code, known_functions)
    rw = Rewrite(code)

    if not src.has_include("guard.h"):
        include_at = 0
    
        for node in src._root.named_children:
            if node.type == "preproc_include":
                include_at = node.start_byte
                break
            
        rw.insert(include_at, '#include "guard.h"\n')
    funcs = src.functions()

    # --- Rewriter 2: wrap indirect calls ---
    for call in src.calls():
        if not call.is_indirect and call.callee_text in ("setjmp", "longjmp"):
            macro = (
                "GUARD_SET_JMP" if call.callee_text == "setjmp" else "GUARD_LONG_JMP"
            )
            rw.replace(call.callee_start, call.callee_end, macro)
        elif call.is_indirect:
            # Insert delimiters instead of replacing the callee: calls inside
            # a callee expression (factory()(), table[index()]) need their own
            # edits preserved, even when the byte ranges are nested.
            rw.insert(call.callee_start, "GUARD_ICALL(")
            rw.insert(call.callee_end, ")")

    # --- Rewriter 3: shadow stack ---
    # Edit only the 'return' keyword and the trailing ';', never the value
    # expression, so Rewriter 2's GUARD_ICALL edits inside it survive.
    for func in funcs:
        prefix = " guard_seal(); GUARD_ENTER();" if func.is_main else " GUARD_ENTER();"
        rw.insert(func.body_open, prefix)
        for r in src.returns_in(func):
            if r.has_value:
                rw.replace(r.start, r.value_start, "GUARD_RETURN(")
                rw.replace(r.value_end, r.end, ");")
            else:
                rw.replace(r.start, r.end, "GUARD_RETURN_VOID();")
        if func.is_void and func.falls_off_end:
            rw.insert(func.body_close, "GUARD_RETURN_VOID(); ")
        elif func.is_main and func.falls_off_end:
            rw.insert(func.body_close, "GUARD_RETURN(0); ")

    # --- Rewriter 1: registration + seal ---
    taken = src.address_taken_functions()
    if taken:
        name = "guard_auto_register"
        while name.encode() in code:
            name += "_"
        ctor = [f"\n__attribute__((constructor)) static void {name}(void) {{"]
        ctor += [
            f"    {declaration}" for declaration in src.registration_declarations(taken)
        ]
        ctor += [f"    guard_register((void *){name});" for name in taken]
        ctor.append("}\n")
        rw.insert(len(code), "\n".join(ctor))

    return rw.result()


# --- END CHANGE CODE HERE ---


# --- Compiler driver ---
def main(argv):
    out = None
    emit_only = False
    cc = os.environ.get("GUARDCC_CC", "gcc")
    inputs, passthrough = [], []
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "-o":
            out = argv[i + 1]
            i += 2
            continue
        if a == "--emit-only":
            emit_only = True
            i += 1
            continue
        if a.endswith(".c"):
            inputs.append(a)
            i += 1
            continue
        passthrough.append(a)
        i += 1
    if not inputs:
        sys.stderr.write("guardcc: no .c input files\n")
        return 1
    sources = []
    for path in inputs:
        with open(path, "rb") as f:
            sources.append((path, f.read()))
    # Header declarations are not parsed, but a function defined in another
    # input .c file must still be recognized when this file takes its address.
    known_functions = set()
    for _, code in sources:
        known_functions.update(Source(code).exported_function_names())
    rewritten = []
    for path, code in sources:
        with open(path[:-2] + ".guard.c", "wb") as f:
            f.write(instrument(code, known_functions))
        rewritten.append(path[:-2] + ".guard.c")
    if emit_only:
        print("\n".join(rewritten))
        return 0
    here = os.path.dirname(os.path.abspath(__file__))
    guard_flags = [
        "-fno-omit-frame-pointer",
        "-fno-optimize-sibling-calls",
        "-falign-functions=16",
        "-pthread",
    ]
    # Keep attack-only flags away from the runtime, as required in Part 1.
    with tempfile.TemporaryDirectory(prefix="guardcc-") as build_dir:
        runtime = os.path.join(build_dir, "guard.o")
        result = subprocess.call(
            [
                cc,
                "-std=gnu11",
                "-Wall",
                "-Wextra",
                *guard_flags,
                "-c",
                f"{here}/../libguard/guard.c",
                "-o",
                runtime,
            ]
        )
        if result:
            return result
        cmd = [
            cc,
            *guard_flags,
            f"-I{here}/../libguard",
            *rewritten,
            runtime,
            *passthrough,
            "-ldl",
        ]
        if out:
            cmd += ["-o", out]
        return subprocess.call(cmd)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
