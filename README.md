# Guard

Guard is a source-level control-flow integrity (CFI) system for C. It protects:

- **Indirect calls** (forward edges): every call through a function pointer is
  checked against a table of valid targets, similar to Microsoft Control Flow
  Guard.
- **Returns** (backward edges): every return address is compared with a copy
  kept on a separate shadow stack.

It is made of a small runtime library and `guardcc`, a tool that adds the checks
to plain C source code automatically.

## Layout

- `libguard/` the runtime library (`guard.c`, `guard.h`)
- `rewriter/` `guardcc`, the source-to-source rewriter (Python, tree-sitter)
- `guardcc` wrapper script to use the rewriter as a compiler
- `testcases/` test programs, by-hand instrumented; `testcases/plain/` holds
  the same programs without instrumentation, for `guardcc`
- `bench/` benchmarks
- `REPORT.md` design notes, security analysis and performance results

## Requirements

- Linux (x86-64), GCC, make
- Python 3 with the packages in `rewriter/requirements.txt`:

```sh
pip install -r rewriter/requirements.txt
```

## Build and test

```sh
make          # build the library and all test programs
make test     # run all tests, including the guardcc tests
make clean    # remove build output
```

## Using guardcc

`guardcc` works like `gcc`:

```sh
./guardcc -o prog a.c b.c
./prog
```

It writes an instrumented copy of each file (`a.guard.c`), compiles it with
the required flags and links it with libguard.

## Benchmarks

```sh
./bench/bench.sh        # writes all timings to bench/results.csv
```

## Note

The attack test cases contain deliberate memory corruption bugs and are built
with `-fno-stack-protector -no-pie -fcf-protection=none`, so that other
protections do not hide the effect of Guard. This is a learning project, not
a production security tool.
