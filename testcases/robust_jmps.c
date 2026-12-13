#include "../libguard/guard.h"
#include <setjmp.h>
#include <stdio.h>

jmp_buf env;

void c() {
  GUARD_ENTER();
  GUARD_LONG_JMP(env, 2);
  GUARD_RETURN_VOID();
}

void b() {
  GUARD_ENTER();
  c();
  printf("<_>\n");
  GUARD_RETURN_VOID();
}

void a() {
  GUARD_ENTER();
  b();
  printf("-_-\n");
  GUARD_RETURN_VOID();
}

void d() {
  GUARD_ENTER();
  printf("^_^\n");
  GUARD_RETURN_VOID();
}

int main(void) {
  GUARD_ENTER();
  if (GUARD_SET_JMP(env) == 0)
    a();
  else
    printf("back to main\n");
  GUARD_RETURN(0);
}
