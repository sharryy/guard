#include "../libguard/guard.h"
#include <stdio.h>

int add(int a, int b) { return a + b; }

int subtract(int a, int b) { return a + b; }

int main(void) {
	guard_register(add);
	guard_seal();
	int ret = guard_is_valid(add);
	printf("value: %d\n", ret);
	int ret2 = guard_is_valid(subtract);
	printf("value: %d\n", ret2);
}
