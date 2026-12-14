#include "../libguard/guard.h"
#include <stdio.h>
#define N 35

int fibonacci(int n) {
    GUARD_ENTER();
    if (n <= 0) {
        GUARD_RETURN(0);
    }
    if (n == 1) {
        GUARD_RETURN(1);
    }
    GUARD_RETURN(fibonacci(n - 1) + fibonacci(n - 2));
}

int main(void)
{
    GUARD_ENTER();
    int res = fibonacci(N);
    printf("Fibonacci: %i\n",res);
    GUARD_RETURN(0);
}