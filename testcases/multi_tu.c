/*
 * multi_tu.c - first TU. Calls, through a pointer, functions defined in
 * multi_tu_ops.c. Uninstrumented plain C: guardcc adds all instrumentation.
 */
#include "multi_tu.h"
#include <stdio.h>

int main(void) {
    binop f = &ops_add;
    binop g;
    {
        /* This prototype must also be available in the generated constructor. */
        extern int ops_mul(int a, int b);
        g = &ops_mul;
    }
    printf("%d %d\n", f(2, 3), g(2, 3));
    return 0;
}
