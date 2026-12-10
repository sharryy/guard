#include "../libguard/guard.h"
#include <assert.h>

int add(int a, int b) { return a + b; }

int sub(int a, int b) { return a - b; }

int main(void) {
  guard_register(add);
  guard_seal();

  // should abort
  guard_register(sub);
}
