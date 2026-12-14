/*
 * fib.c - call-heavy benchmark: recursive Fibonacci through a function pointer.
 *
 *   (none)                     unprotected baseline
 *   -DBENCH_FWD                forward edge only  (GUARD_ICALL)
 *   -DBENCH_BWD                backward edge only (GUARD_ENTER/GUARD_RETURN)
 *   -DBENCH_FWD -DBENCH_BWD    both
 */
#include "../libguard/guard.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#ifdef BENCH_FWD
#define ICALL(fp) GUARD_ICALL(fp)
#else
#define ICALL(fp) (fp)
#endif

#ifdef BENCH_BWD
#define ENTER() GUARD_ENTER()
#define RETURN(expr) GUARD_RETURN(expr)
#else
#define ENTER() ((void)0)
#define RETURN(expr) return (expr)
#endif

static long fib(int n);

// volatile: the compiler cannot turn the indirect calls back into direct ones
static long (*volatile fib_ptr)(int) = fib;

static long fib(int n) {
  ENTER();
  if (n < 2) {
    RETURN(n);
  }
  RETURN(ICALL(fib_ptr)(n - 1) + ICALL(fib_ptr)(n - 2));
}

int main(int argc, char **argv) {
  int n = argc > 1 ? atoi(argv[1]) : 32;
  struct timespec start, end;

  guard_register(fib);
  guard_seal();

  if (clock_gettime(CLOCK_MONOTONIC, &start) != 0) {
    perror("clock_gettime");
    return 1;
  }

  long result = ICALL(fib_ptr)(n);

  if (clock_gettime(CLOCK_MONOTONIC, &end) != 0) {
    perror("clock_gettime");
    return 1;
  }

  double secs =
      (end.tv_sec - start.tv_sec) + (end.tv_nsec - start.tv_nsec) / 1e9;
  fprintf(stderr, "fib(%d) = %ld\n", n, result);
  printf("%.6f\n", secs);
  return 0;
}
