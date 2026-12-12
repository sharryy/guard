#include "../libguard/guard.h"
#include "attack.h"
#include <stdint.h>
#include <stdio.h>

void win(void) {
  printf("hijacked: win() ran\n");
  _exit(HIJACKED_STATUS);
}

int greet(void) {
  GUARD_ENTER();
  void *addr = attacker_lookup("win");
  void *frame = __builtin_frame_address(0);
  *(volatile uintptr_t *)((char *)frame + 0x8) = (uintptr_t)addr;
  GUARD_RETURN(1);
}

int main(void) {
  GUARD_ENTER();
  greet();
  GUARD_RETURN(1);
}
