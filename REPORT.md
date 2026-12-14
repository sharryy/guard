# Guard — Report

## Group members

| Member | Parts |
|---|---|
| Shehryar | Part 1, Part 3, Part 4 |
| Ali | Part 1, Part 2 |
| Valentin | Part 1, Part 2 |
| TODO | Part 1, Part 2 |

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
  table (using `DT_HASH` or `DT_GNU_HASH` for the count). Functions picked at
  load time, such as `strlen`, are resolved with `dlsym`. The table is
  read-only after sealing.
- **setjmp/longjmp.** `GUARD_SET_JMP` saves the shadow stack depth for that
  buffer. `GUARD_LONG_JMP` restores it before jumping, and refuses to jump into
  a function that has already returned.
- **Threads.** The shadow stack is thread-local. It is allocated on a thread's
  first guarded call and freed when the thread exits.
- **Limitations.** Libraries opened with `dlopen` after startup are not
  covered. `sigsetjmp`/`siglongjmp` are not handled.

**Fine-grained CFI (optional).** in fine grained analysis we had 2 options to do , one is the matrix part where each row represent every caller and column represents every callable function and the value of 1 indicates that the edge exists between them. THe problem with this approach is that the space complexity explodes with increase in the number of indirectly callable functions given if we want pre-establish if a specific library function is callable or not we need to establish that edge otherwise if all library functions are considered to be valid, then sysem() or execve are as valid as a simple printf() . second problem is tht the whole space is sparse, meaning if we have a 1000x1000 matrix in a fairly small codebase then there might be some edges which are valid so it's wasting a lot of space for nothing. Another possible option was to use adjacency list and my current approach which is just basically same as we have done the process of storing library names. SO, plan in that hashing is to keep the space double as the number of entries could bewith power of 2 size. This power of 2 ensures that modulo can be done in a fastr (&) way than plain modulo. THe difference i can see with adjaceny list is that i think that in adjacency list, we have a linkedlist at every hash table so to avoid collisions and if there is collision yyou have to traverse the linkedlist to find the correct one. And that linkedlist needs to be malloc'ed if we store a pointer and since it's not mmaped it can be updated so someone can update heap and make it the way they want. The hashtable approach just traverse linearly from that slot, mmaped , readonly so it's more secure (AFAIK). The only decision is to use a good hash function which spread the value evenly. fibanoicc hashing is known to perform better than integer modulo operations because multiplication  stores information in upward bits sso we try to extract it from here. And some assumptions we had to take here so to not break the whole test cases was that instead of changing existing regiter function signature, we added a new method called register_edge which can take both pointers of caller and callee and registers both and in the process if callee appears to be a valid poitner we register it as  a valid coarse target as well. We don't do that for caller since it's flawed assumption that caller can be called from anywhere when only valid thing we can assume is that callee can be called from user-space code. And we added another thing called is guard_is_valid_edge which checks it in the hash table and make sures that hash exists. and simple guard_is_valid checks coarse target to make sure that nothing else breaks. the complexity of that hashing isn't strictly O[1] since we have to do linear probes but it's still a decent tradeoff with the space and complexity and everything else especially for the purpose of the project. 

also, we added another category of tests called must_abort because we believe some tests weren't benign and weren't attack (doesn't hijack etc) it's just plain validation where benging would fail becaose of exit code check and to make them fit to attack, we have to perform some sort of dance which is not reasonable so the third clean category is that tests which should plianly abort with SIGABRT (134) as 128+6 exit code. 

secondly the code for collecting symbols was copied from some source which are already cited in codebase to give credits to original author. 

in collecting symbols for IFUNC, we have to call dlsym so it can resolve actual most optimised method based on architecture and everything. 

## Part 4

### Security analysis

1. **Calling a different valid target** (test `bypass`). Guard only checks that
   the target is some registered function, not that this call site should
   reach it. `bypass` redirects a callback to `admin_shell()`, which is
   registered, and the call passes. The fine-grained extension would stop
   this.
2. **Data-only attacks.** Changing ordinary data, such as an `is_admin` flag,
   changes what the program does without touching any function pointer or
   return address, so Guard sees nothing.
3. **Writing to the shadow stack.** The shadow stack is normal writable memory.
   An attacker who can write anywhere can change both the return address and
   its shadow copy, and the check passes. Plus the pointers to these structures are itself writable. if an attacker has access to these pinters, he can just create a rogue similar data structure and just update the pointers to that he doesn't need those mmaped pages protection at all. 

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
