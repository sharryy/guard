#include "../libguard/guard.h"
#include <stdio.h>
#include <string.h>

void foo() {
  GUARD_ENTER();
  GUARD_ICALL_FG(foo, printf);
  printf("<>-<>-<>");
  GUARD_RETURN_VOID();
}

int main(void) {
  GUARD_ENTER();
  guard_register_fine_grained(foo, strlen);
  guard_seal();

  foo();

  GUARD_RETURN(0);
}
