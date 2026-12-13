#include "../libguard/guard.h"
#include "attack.h"
#include <stdio.h>

void stranger(void) {
  printf("welcome again :)\n");
  _exit(HIJACKED_STATUS);
}

void friend(void) { printf("welcome.\n"); }

static void greet(void) {
  printf("hello\n");
  GUARD_ICALL_FROM(greet, stranger)();
}

int main(void) {
  GUARD_ENTER();
  guard_register_edge(greet, friend);
  guard_register(stranger); // <-- registered but without edge to greet()
  guard_seal();

  greet();

  (void)attacker_lookup;
  GUARD_RETURN(0);
}
