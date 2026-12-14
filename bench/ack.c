#include "../libguard/guard.h"
#include <stdio.h>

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

#define M 3
#define N 11


unsigned long long ackermann(unsigned int m, unsigned int n) {
    ENTER();
    if (m == 0) {
        RETURN(n + 1);
    }
    if (n == 0) {
        RETURN(ackermann(m - 1, 1));
    }
    RETURN(ICALL(ack_ptr)(m - 1, ICALL(ack_ptr)(m, n - 1)));
}

static long (*volatile ack_ptr)(unsigned int m, unsigned int n) = ackermann;

int main(void) {
    struct timespec start,end;

    guard_register(ackermann);
    guard_seal();

    if(clock_gettime(CLOCK_MONOTONIC, &start) != 0){
        perror("clock_gettime");
        return 1;
    }

    long result = ICALL(ack_ptr)(M,N);

    if(clock_gettime(CLOCK_MONOTONIC, &start) != 0){
        perror("clock_gettime");
        return 1;
    }
    
    double secs = (end.tv_sec - start.tv_sec) + (end.tv_nsec - start.tv_nsec) / 1e9;

    fprintf(stdout,"ack(%d,%d) = %ld\n",M,N ,result);
    printf("%.6f\n",secs);
    return 0;
}