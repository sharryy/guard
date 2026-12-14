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
#define N 10

unsigned long long ackermann(unsigned int m, unsigned int n);

static unsigned long long (*volatile ack_ptr)(unsigned int m, unsigned int n) = ackermann;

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

int main(void) {
    
    struct timespec start,end;

    guard_register(ackermann);
    guard_seal();

    if(clock_gettime(CLOCK_MONOTONIC, &start) != 0){
        perror("clock_gettime");
        return 1;
    }

    unsigned long long result = ICALL(ack_ptr)(M,N);

    if(clock_gettime(CLOCK_MONOTONIC, &end) != 0){
        perror("clock_gettime");
        return 1;
    }
    
    double secs = (end.tv_sec - start.tv_sec) + (end.tv_nsec - start.tv_nsec) / 1e9;

    fprintf(stderr,"ack(%d %d) = %llu\n",M,N ,result);
    printf("%.6f\n",secs);
    return 0;
}