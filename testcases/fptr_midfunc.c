#include "../libguard/guard.h"
#include <stdio.h>

int add(int a, int b) {
  GUARD_ENTER();
  GUARD_RETURN(a + b);
}

int main(void) {
  GUARD_ENTER();
  guard_register(add);
  guard_seal();

  printf("%d", GUARD_ICALL(add)(2, 3));
}
