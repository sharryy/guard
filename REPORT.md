# Guard — Report

## Group members

| Member | Parts |
|---|---|
| Shehryar | Part 1, Part 3, Part 4 |
| Ali | Part 1, Part 2 |
| Valentin | Part 1, Part 2 |
| André | Part 1, Part 2, Part 4 |

## Part 1

**Call target table.** A bitmap over the text segment (`__executable_start` to
`_etext`), one bit per 16-byte slot, allocated with `mmap` and made read-only
with `mprotect` in `guard_seal()`. A lookup is one bit read. Addresses that are
not a multiple of 16 are rejected, so the middle of a function is never valid.

**Shadow stack.** A separate `mmap` area of 64 pages (32768 entries) with a
`PROT_NONE` page on each side, so overflow and underflow crash cleanly.

**Why tail calls break the shadow stack.** With a tail call (`return g(x);`)
the compiler can replace the call with a jump. `f` then never returns, so its
shadow stack entry is never removed, and the next return is compared with the
wrong entry. That is a false alarm in a correct program. We build with
`-fno-optimize-sibling-calls` to keep every call a real call and return.

## Part 2

**Why not seal in a constructor.** Each file registers its functions in its
own constructor, and C does not define the order of constructors across
files. A seal in a constructor could run before another file's registrations,
which would then fail. `main` runs after all constructors, so guardcc puts
`guard_seal()` at the start of `main`.

**Limitations.**

1. Code inside macros is not seen. A call hidden in `#define CALL(f) f()` is
   not instrumented.
2. Headers and object files are not analysed. A function pointer variable
   declared only in a header is not known to the scope tracker, so a call
   through it is treated as a direct call and left unprotected.

Note: the driver part of `guardcc.py` (marked "do not modify") was changed so
that it scans all input files first, which `multi_tu` needs.

## Part 3

- **Library functions.** At startup, `dl_iterate_phdr` visits every loaded
  library and stores the address of every function from its dynamic symbol
  table (using `DT_HASH` or `DT_GNU_HASH` for the count). For GNU indirect
  functions such as `strlen`, the library picks the best version for the CPU
  at load time, so we call `dlsym` to get the address that was actually
  chosen. The table is read-only after sealing. The symbol walking code is
  based on a Stack Overflow answer, which is cited in `guard.c`.
- **setjmp/longjmp.** `GUARD_SET_JMP(env)` expands to
  `setjmp(guard_save_jmp(env))`, which saves the shadow stack depth for that
  buffer. It is written this way because the C standard only allows `setjmp`
  in a few places, such as an `if` condition, so it cannot be hidden inside a
  helper function or a statement expression. `GUARD_LONG_JMP` restores the
  depth before jumping, and refuses to jump into a function that has already
  returned.
- **Threads.** The shadow stack is thread-local. It is allocated on a thread's
  first guarded call and freed when the thread exits.
- **Limitations.** Libraries opened with `dlopen` after startup are not
  covered. `sigsetjmp`/`siglongjmp` are not handled.

The `robust` test uses all three together: two threads each jump back over a
function with `longjmp` and then call `strlen` through a pointer, and `main`
calls `puts` through a pointer obtained with `dlsym`. Its output is the same
with and without Guard.

### Fine-grained CFI (optional)

**Options we considered.**

1. *Adjacency matrix.* One row per caller, one column per callable function,
   and a 1 where the call is allowed. This grows with the square of the number
   of functions. It also has to include library functions: if every library
   function were simply allowed, `system()` or `execve()` would be as valid as
   `printf()`. Most of the matrix would be zeros, so a 1000 x 1000 matrix for a
   small program would mostly waste space.
2. *Adjacency list.* A hash table where each slot holds a linked list. The list
   nodes would be allocated with `malloc` on the heap, which stays writable, so
   an attacker could change them.
3. *Hash table of (caller, callee) pairs.* This is what we chose. It is the
   same kind of table we already use for library functions: open addressing
   with linear probing. It is allocated with `mmap` and made read-only in
   `guard_seal()`, so it cannot be changed afterwards.

**How it works.**

- The table has a fixed size of 1024 slots, a power of two, so the slot index
  can be computed with a cheap `&` instead of a modulo. It is meant to stay
  much larger than the number of edges, so that most slots are empty.
- The slot is chosen with Fibonacci hashing: the address is multiplied by a
  large constant and the top bits are used, because multiplication moves the
  information into the upper bits. Caller and callee are multiplied by
  different constants and combined with XOR, so `A -> B` and `B -> A` end up in
  different slots.
- On a collision, the next slots are checked one by one until the pair or an
  empty slot is found. A lookup is therefore O(1) on average, and gets slower
  as the table fills up. We think this is a reasonable trade-off between space
  and speed for this project.

**API.** We kept `guard_register` unchanged so that the existing code and tests
keep working, and added two functions:

- `guard_register_edge(caller, callee)` stores the pair. The callee is also
  registered as a normal coarse-grained target (or, for a library function,
  must already be in the library table). The caller is not registered: being a
  caller says nothing about whether it may itself be called indirectly.
- `guard_is_valid_edge(caller, callee)` checks that the pair is in the table.
  `GUARD_ICALL_FROM(caller, callee)` uses it. Plain `guard_is_valid` still only
  checks the coarse-grained table, so nothing else changes.

This is not integrated with guardcc, as allowed by the assignment. The
`fine_grained` test registers `greet -> friend` and registers `stranger` only
as a normal target. The call from `greet` to `friend` works, and the call from
`greet` to `stranger` is stopped.

### Test categories

Besides benign and attack tests, we added a third group, `MUST_ABORT`. These
tests are neither normal programs nor hijacks: they check that Guard stops the
program when stopping is the correct result, for example registering after
sealing, registering an invalid address, a full shadow stack, a `longjmp` to a
function that has already returned, or a call without a registered edge. They
would fail the benign check because of their exit code,
and making them look like attacks would be artificial. They pass when the
program ends with `SIGABRT` (exit code 134, which is 128 + 6).

## Part 4

### Security analysis

1. **Calling a different valid target** (test `bypass`). Guard only checks that
   the target is some registered function, not that this call site should
   reach it. `bypass` redirects a callback to `admin_shell()`, which is
   registered, and the call passes. The fine-grained extension would stop
   this.
2. **Data-only attacks** (test `bypass2`). Changing ordinary data, such as an
   `is_admin` flag, changes what the program does without touching any
   function pointer or return address, so Guard sees nothing. In `bypass2`, a
   `memcpy` into an 8-byte stack buffer overflows into the local `is_admin`
   variable next to it, and the program then takes the admin path through
   normal, legitimate code. The function is fully instrumented, and its calls
   even use the fine-grained checks (`GUARD_ICALL_FROM`), but none of them
   fires, because every call goes to an allowed target. The admin path ends
   the program before the function returns, so the shadow stack is never
   checked. The stack layout differs between the plain and the instrumented
   build, so the payload repeats the value 1 to reach the flag in both (found
   with gdb at `-O0`).
3. **Writing to the shadow stack.** The shadow stack is normal writable memory.
   An attacker who can write anywhere can change both the return address and
   its shadow copy, and the check passes. The tables themselves are read-only
   after sealing, but the global variables that point to them (`bm`,
   `hash_set`, `stack`) are ordinary writable memory. An attacker can build a
   fake table elsewhere and change one of these pointers to it, which avoids
   the read-only protection completely.

### Performance

Benchmark: `bench/fib.c`, recursive Fibonacci where every call goes through a
function pointer. It is built in four versions, at both `-O0` (as used for the
tests) and `-O2`, and run with `./bench/bench.sh 11 32`, which writes all
timings to `bench/results.csv`.

| Configuration | `-O0` median (s) | `-O0` overhead | `-O2` median (s) | `-O2` overhead |
|---|---|---|---|---|
| none | 0.187 | — | 0.155 | — |
| forward edge only | 0.606 | +224% | 0.290 | +87% |
| backward edge only | 0.703 | +276% | 0.517 | +234% |
| both | 1.094 | +485% | 0.641 | +314% |

Median of 11 runs each, fib(32) (about 7 million calls).

Test machine: a QEMU virtual machine without hardware acceleration, so the CPU
is emulated in software.

- CPU: 4 virtual cores, reported as "Intel Core Processor (Skylake)", one
  thread per core
- Memory: 3.8 GiB
- OS: Kali Linux Rolling, kernel 6.19.14
- Compiler and C library: GCC 15.3.0, glibc 2.43

Because the CPU is emulated, all times are slower than on real hardware, and
the overhead percentages may also differ from a real machine.

To check the noise, we ran the whole benchmark four times. The medians stayed
within about 3% of each other, except for one `-O0` baseline run that was
about 9% slower. At `-O2` the overheads ranged from +87% to +91% (forward),
+234% to +242% (backward) and +314% to +328% (both). The table shows the
first of the four runs.

The backward edge costs more because every function call
adds two calls into the library (push and check), while the forward edge adds
one call and a bitmap lookup. At `-O0` the overhead is higher because the
library itself is not optimised, so each check takes longer. The overhead
looks large in general because `fib` does almost no work per call; in a normal
program the same cost is spread over much more work.

#### Other benchmarks:

To add diversity into our benchmarking, we will use:
* `fib.c`: Recursive Fibonacci where every call goes through a
function pointer. Will calculate fib(35).
* `ack.c`: Recursive Ackermann function where every call goes through a
function pointer. Will calculate ackermann(3,10)
* `qsort.c`: A self-implemented quicksort where every comparator call goes through a function pointer. Will sort an array of 10000 elements.

All of these programs were ran 11 times on each configuration-optimization.

To evaluate the overhead on native hardware, we migrated the benchmarks to a physical machine with the following specs:

- CPU: 12th Gen Intel(R) Core(TM) i5-12500H, 2500 Mhz, 12 main procesors, 16 logical procesors.
- Memory: 16 GiB
- OS: Windows 11 Home (10.0.22631) with WSL Ubuntu 24.04.5 LTS
- Compiler and C library: GCC 13.3.0, Ubuntu GLIBC 2.39

If you want to test the benchmarks on your pc, just execute `bench.sh`, this script will compile and execute each of the 3 tests with their respective different configurations and optimizations.
The result of each run is written into CSV format in `bench/results.csv` also, to help with the readability an AWK script `bench/median.awk` automatically will read the CSV and calculate the median for each configuration-optimization and will print a Markdown style table on stdout.

------------------------------

**`fib.c` benchmarking report table**

| Configuration | `-O0` median (s) | `-O0` overhead | `-O2` median (s) | `-O2` overhead |
| :-----------: | :--------------: | :------------: | :-------------: | :------------: |
| None          |         0.082871 |            --- |        0.059009 |            --- |
| Forward edge  |         0.229754 |          ~177% |        0.110933 |           ~88% |
| Backward edge |         0.241213 |          ~191% |        0.118237 |          ~100% |
| Both          |         0.342103 |          ~313% |        0.178881 |          ~203% |

**`ack.c` benchmarking report table**

| Configuration | `-O0` median (s) | `-O0` overhead | `-O2` median (s) | `-O2` overhead |
| :-----------: | :--------------: | :------------: | :-------------: | :------------: |
| None          |         0.402255 |            --- |        0.286683 |            --- |
| Forward edge  |         0.606582 |           ~51% |        0.391047 |           ~36% |
| Backward edge |         0.735822 |           ~83% |        0.502787 |           ~75% |
| Both          |         0.863428 |          ~115% |        0.554955 |           ~94% |

**`qsort.c` benchmarking report table**

| Configuration | `-O0` median (s) | `-O0` overhead | `-O2` median (s) | `-O2` overhead |
| :-----------: | :--------------: | :------------: | :-------------: | :------------: |
| None          |         0.125542 |            --- |        0.020966 |            --- |
| Forward edge  |         0.220096 |           ~75% |        0.062521 |          ~198% |
| Backward edge |         0.259648 |          ~107% |        0.083978 |          ~301% |
| Both          |         0.333859 |          ~166% |        0.121812 |          ~481% |