#!/usr/bin/env python3
import os
import subprocess
import sys

from guardlib import Source, Rewrite


# --- CHANGE CODE HERE ---
def instrument(code: bytes) -> bytes:
    src = Source(code)
    rw = Rewrite(code) # The rewriter modifies raw bytes of the original source code

    # Include our library
    if not src.has_include("guard.h"):
        rw.insert(0, '#include "guard.h"\n')

    # --- Rewriter 2: wrap indirect calls ---
    for call in src.calls():
        if call.is_indirect:
            rw.insert(call.callee_start, "GUARD_ICALL(")
            rw.insert(call.callee_end, ")")
        elif call.callee_text == "setjmp":
            rw.replace(
                call.callee_start, call.callee_end, "GUARD_SET_JMP"
            )
        elif call.callee_text == "longjmp":
            rw.replace(
                call.callee_start, call.callee_end, "GUARD_LONG_JMP"
            )

    # --- Rewriter 3: shadow stack ---
    for func in src.functions():
        if func.is_main:
            rw.insert(func.body_open, "\n    guard_seal();\n    GUARD_ENTER();")
        else:
            rw.insert(func.body_open, "\n    GUARD_ENTER();")

        for ret in src.returns_in(func):
            if ret.has_value:
                rw.replace(ret.start, ret.value_start, "GUARD_RETURN(")
                rw.replace(ret.value_end, ret.end, ");")
            else:
                rw.replace(ret.start, ret.end, "GUARD_RETURN_VOID();")

        if func.falls_off_end:
            if func.is_void:
                rw.insert(func.body_close, "\n    GUARD_RETURN_VOID();\n")
            elif func.is_main:
                rw.insert(func.body_close, "\n    GUARD_RETURN(0);\n")
                       
    # --- Rewriter 1: registration + seal ---
    taken = src.address_taken_functions()
    if taken:
        constructor_name = "guard_auto_register"
        while constructor_name.encode() in code:
            constructor_name += "_"

        lines = [
            "\n__attribute__((constructor))",
            f"static void {constructor_name}(void) {{"
        ]
        for name in taken:
            lines.append(f"    guard_register((void *)&{name});")
        lines.append("}\n")

        rw.insert(len(code), "\n".join(lines))
        
        
        
    return rw.result()
# --- END CHANGE CODE HERE ---


# --- DO NOT MODIFY ---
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
    rewritten = []
    for path in inputs:
        with open(path, "rb") as f:
            code = f.read()
        with open(path[:-2] + ".guard.c", "wb") as f:
            f.write(instrument(code))
        rewritten.append(path[:-2] + ".guard.c")
    if emit_only:
        print("\n".join(rewritten))
        return 0
    here = os.path.dirname(os.path.abspath(__file__))
    guard_flags = ["-fno-omit-frame-pointer", "-fno-optimize-sibling-calls", "-falign-functions=16"]
    cmd = [cc, *guard_flags, f"-I{here}/../libguard",
           *rewritten, f"{here}/../libguard/guard.c", *passthrough]
    if out:
        cmd += ["-o", out]
    return subprocess.call(cmd)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
