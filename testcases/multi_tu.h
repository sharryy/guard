#ifndef MULTI_TU_H
#define MULTI_TU_H

typedef int (*binop)(int, int);

/* The only address-taking occurs in the other translation unit. */
int ops_add(int a, int b);

#endif /* MULTI_TU_H */
