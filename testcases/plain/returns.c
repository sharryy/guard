/* Nested/unbraced returns, void fall-through and main's implicit return. */
/* A comment saying "guard.h" must not be mistaken for an include. */
#include <stdio.h>
#include <stdlib.h>

static int calls;
static const int values[] = {42, 7};
typedef void no_value;

static int next(void) { return ++calls; }
static int guard_auto_register(int value) { return value; }
static const int *array_pointer(void) { return values; }

static int choose(int value, int (*callback)(void)) {
    if (value > 0)
        return callback();
    else if (value < 0)
        return -1;
    {
        return calls;
    }
}

static void early(int value) {
    if (value)
        return;
    calls++;
}

static no_value alias_return(int value) {
    if (value)
        return;
    calls++;
}

static void *pointer_result(int value) {
    if (value)
        return &calls;
    else
        return NULL;
}

static void both_branches(int value) {
    if (value)
        return;
    else
        return;
}

static _Noreturn void fatal(void) {
    exit(2);
}

int main(void) {
    early(1);
    early(0);
    alias_return(1);
    alias_return(0);
    both_branches(1);
    int result = guard_auto_register(choose(1, &next));
    result += choose(-1, &next) + choose(0, &next);
    if (!pointer_result(1) || pointer_result(0) || calls != 3)
        fatal();
    printf("returns: %d %d %d\n", result, calls, array_pointer()[0]);
    /* A conforming C main returns 0 when control reaches this closing brace. */
}
