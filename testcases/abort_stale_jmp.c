#include "../libguard/guard.h"
#include <setjmp.h>
#include <stdio.h>

jmp_buf env1;
jmp_buf env2;

void g() {
  GUARD_ENTER();
  GUARD_LONG_JMP(env2, 10); // <--- g trying to jumpin f's slot -> BLOCKED
  GUARD_RETURN_VOID();
}

void foo() {}

void f() {
  GUARD_ENTER();
  if (GUARD_SET_JMP(env2) == 0) {
    // do somthing
  }
  GUARD_RETURN_VOID();
}

int main(void) {
  GUARD_ENTER();

  f();

  // f goes out-of-frame after this but jmp-entry still exists
  // so g would try to jump to it.
  if (GUARD_SET_JMP(env1) == 0) {
    g();
  }

  GUARD_RETURN(0);
}
