#include "../libguard/guard.h"
#include "attack.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Initially Tried using filler bytes and only copied return address
// in specific slot but that was very unreliable.
// So, best bet is to spray same return address everywhere to make it
// more reliable.
static char payload[64] = {
    0x61, 0x62, 0x63, 0x64, // input filler
    0x61, 0x62, 0x63, 0x64, // input filler
    0x61, 0x62, 0x63, 0x64, // stack space filler
    0x61, 0x62, 0x63, 0x64, // stack space filler
};

void win(void) {
  printf("hijacked: win() ran\n");
  _exit(HIJACKED_STATUS);
}

// This is "easier" way of over-writing return address
// by using frame pointer. As ret-addr is always at 0x8
// of frame in -O0 and lack of protections, this should
// almost always works. "Harder" way would be to overflow
// a input buffer saved in stack.
int greet(void) {
  GUARD_ENTER();
  void *addr = attacker_lookup("win");
  void *frame = __builtin_frame_address(0);
  *(volatile uintptr_t *)((char *)frame + 0x8) = (uintptr_t)addr;
  GUARD_RETURN(1);
}

// This is the "nastier" way to demo the buffer-overflow.
// Since any addition in stack can change the layout and make
// it hard to reproduce.
__attribute__((noinline)) void help(volatile size_t length) {
  GUARD_ENTER();
  char buf[8];
  memcpy(buf, payload, length); // Intentional overflow
  GUARD_RETURN_VOID();
}

int main(void) {
  GUARD_ENTER();
  // the reason to prepare payload in main to keep the stack layout
  // in help() relatively more stable.
  void *target = attacker_lookup("win");
  memcpy((char *)payload + 0, &target, 8);
  memcpy((char *)payload + 8, &target, 8);
  memcpy((char *)payload + 16, &target, 8);
  memcpy((char *)payload + 24, &target, 8);
  memcpy((char *)payload + 32, &target, 8);
  memcpy((char *)payload + 40, &target, 8);
  memcpy((char *)payload + 48, &target, 8);
  memcpy((char *)payload + 56, &target, 8);
  help(64);
  GUARD_RETURN(1);
}
