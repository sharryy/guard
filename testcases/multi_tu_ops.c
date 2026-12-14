/*
 * multi_tu_ops.c - second TU. Defines the functions that multi_tu.c calls
 * through a pointer. Their addresses are taken only in multi_tu.c, so that
 * translation unit must register them before sealing in main.
 */
#include "multi_tu.h"

int ops_add(int a, int b) { return a + b; }
int ops_mul(int a, int b) { return a * b; }
