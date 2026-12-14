/*
 * bypass.c - coarse-grained CFI bypass: call a *different* valid target.
 *
 * admin_shell() is legitimately address-taken (it sits in admin_actions[]),
 * so it is registered. Guard only checks "is this the start of a registered
 * function?", not "may this call site reach it?", so redirecting on_click to
 * admin_shell() passes GUARD_ICALL. The hijack succeeds with and without Guard.
 */
#define _GNU_SOURCE

#include "../libguard/guard.h"
#include "attack.h"
#include <string.h>

static int is_admin = 0;

static void greet(void) {
  GUARD_ENTER();
  printf("hello\n");
  GUARD_RETURN_VOID();
}

// Valid target, but it should only ever be reached through admin_actions[].
void admin_shell(void) {
  printf("bypass: admin_shell() ran\n");
  _exit(HIJACKED_STATUS);
}

static void (*admin_actions[])(void) = {admin_shell};

struct widget {
  char name[16];
  void (*on_click)(void);
};

int main(void) {
  GUARD_ENTER();
  guard_register(greet);
  guard_register(admin_shell);
  guard_seal();

  if (is_admin) {
    GUARD_ICALL(admin_actions[0])(); // the only legitimate way in
  }

  struct widget w;
  w.on_click = greet;

  // The "attacker" overflows name into on_click, this time with a valid target.
  void *target = attacker_lookup("admin_shell");
  memcpy(w.name, &target, sizeof target);
  memcpy(&w.on_click, &target, sizeof target);

  GUARD_ICALL(w.on_click)(); // passes: admin_shell is registered

  printf("on_click returned normally\n");
  GUARD_RETURN(0);
}
