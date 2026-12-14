#include "../libguard/guard.h"
#include <stdio.h>

#define M 3
#define N 11

unsigned long long ackermann(unsigned int m, unsigned int n) {
    GUARD_ENTER();
    if (m == 0) {
        GUARD_RETURN(n + 1);
    }
    if (n == 0) {
        GUARD_RETURN(ackermann(m - 1, 1));
    }
    GUARD_RETURN(ackermann(m - 1, ackermann(m, n - 1)));
}

int main(void) {
    GUARD_ENTER();
    printf("A(%i, %i) = %llu\n", M, N, ackermann(M, N));
    GUARD_RETURN(0);
}