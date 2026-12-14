/* Wrapping an outer callee must preserve calls nested inside that callee. */
#include <stdio.h>

typedef int (*operation)(int);
typedef operation (*factory)(void);

static int add(int value) { return value + 1; }
static operation get_target(void) { return &add; }
static factory get_factory(void) { return &get_target; }

static int (*explicit_factory(int (*choice)(int)))(int) {
    if (choice(1) < 0)
        return &add;
    return choice;
}

int main(void) {
    operation pointer = &add;
    operation table[] = {&add};
    factory make = &get_target;
    factory factories[] = {&get_target};
    struct holder { operation callback; } object = {&add};
    struct holder *object_pointer = &object;
    int index = 0;
    int total = (*pointer)(1);
    total += table[index++](2);
    total += get_target()(3);
    total += make()(4);
    total += get_factory()()(5);
    total += factories[0]()(6);
    total += explicit_factory(&add)(7);
    total += object_pointer->callback(8);
    printf("nested: %d, index=%d\n", total, index);
    return index != 1;
}
