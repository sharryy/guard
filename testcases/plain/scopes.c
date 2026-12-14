/* Lexical blocks, declaration points, parameters and for-loop scopes. */
#include <stdio.h>

typedef int (*operation)(int);
typedef int callable(int);

/* Not static: the block-scope "extern" redeclarations below must match it. */
int action(int value) { return value + 1; }
static int later(int value) { return value + 2; }
static int other(int value) { return value * 3; }
static int initializer_only(int value) { return value + 5; }
static operation global_callback = &other;

static int parameter(operation action) {
    return action(2);
}

/* The name inside a callback prototype is not a parameter of this function. */
static int prototype_parameter(int (*callback)(int action)) {
    return action(3) + callback(3);
}

/* A function-typed parameter is adjusted to a function pointer by C. */
static int function_parameter(int callback(int), int value) {
    return callback(value);
}

int main(void) {
    operation initialized = initializer_only;  /* C also permits omitting &. */
    int total = action(1);
    total += initialized(2);
    {
        /* The later variable must not affect the preceding direct call. */
        total += later(1);
        operation later = &other;
        total += later(2);
    }
    total += later(3);
    {
        operation action = &other;
        total += action(2);
        {
            /* This declaration restores the real function in this block. */
            extern int action(int);
            total += action(3);
        }
        {
            extern callable action;
            total += action(4);
        }
        total += action(4);
    }
    total += action(5);
    {
        /* Values and addresses of a local variable are not function escapes. */
        int action = 7;
        int *pointer = &action;
        total += *pointer;
    }
    for (operation action = &other; action; action = 0)
        total += action(2);
    total += action(6);
    total += global_callback(3);
    total += parameter(&other) + prototype_parameter(&other);
    total += function_parameter(&other, 2);
    printf("scopes: %d\n", total);
    return 0;
}
