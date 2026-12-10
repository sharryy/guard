#include "../libguard/guard.h"
#include <assert.h>

int add(int a, int b) { return a + b; };

__attribute__((constructor)) static void init(void) { guard_register(add); }

int main(void) {
  guard_seal();

  assert(guard_is_valid(add) != 0);
}
