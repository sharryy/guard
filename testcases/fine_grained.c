#include "../libguard/guard.h"
#include <stdio.h>

void stranger(void) {
  GUARD_ENTER();
  printf("welcome again :)\n");
  GUARD_RETURN_VOID();
}

void friend(void) {
  GUARD_ENTER();
  printf("welcome.\n");
  GUARD_RETURN_VOID();
}

static void greet(void) {
  GUARD_ENTER();
  printf("hello\n");
  GUARD_ICALL_FROM(greet, friend)();
  GUARD_ICALL_FROM(greet, stranger)();
  GUARD_RETURN_VOID();
}

int main(void) {
  GUARD_ENTER();
  guard_register_edge(greet, friend);
  guard_register(stranger); // <-- registered but without edge to greet()
  guard_seal();

  greet();

  GUARD_RETURN(0);
}
