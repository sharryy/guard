#define _GNU_SOURCE

#include "../libguard/guard.h"
#include "attack.h"
#include <stdio.h>
#include <string.h>

// The one at ninth index overwrites flag in normal build but instrumented build
// changes offsts so they live (0x7fffffffdf44 - 0x7fffffffdf00) = 0x44
// bytes apart so need to spray values again
static char payload[128] = {
    0x12, 0x34, 0x56, 0x78, 0x9a, 0x9b, 0x9c, 0x9d,
    0x01, // <--- this overwrites is-admin value in stack in plain build
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,
    0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00,
    0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00,
    0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01,
    0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,
    0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,
};

void f(volatile size_t length) {
  GUARD_ENTER();
  // something to differentiate as 0 can be default value and hard to
  // differentiate in gdb. This would make it better
  int is_admin = 64;
  char buf[8] = "DumBaSS";
  GUARD_ICALL_FROM(f, memcpy)(buf, payload, length);

  if (is_admin == 1) {
    GUARD_ICALL_FROM(f, printf)("gotchu\n");
    _exit(HIJACKED_STATUS);
  }

  GUARD_ICALL_FROM(f, printf)("^-^");
  GUARD_RETURN_VOID();
}

int main(void) {
  GUARD_ENTER();
  guard_register(f);
  guard_register_edge(f, printf);
  guard_register_edge(f, memcpy);
  guard_seal();
  f(128);
  (void)attacker_lookup;
  GUARD_RETURN(0);
}
