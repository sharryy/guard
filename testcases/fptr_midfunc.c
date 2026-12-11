/*
 * fptr_midfunc.c - mid-function ptr clobber.
 */
#include "../libguard/guard.h"
#include "attack.h"
#include <stdint.h>
#include <string.h>

int authorized = 0;

typedef void (*fptr)(void);

void win(void) {
  printf("hijacked: win() ran\n");
  _exit(HIJACKED_STATUS);
}

void greet(void) {
  if (!authorized) {
    printf("hello\n");
    return;
  }

  // to make offsets reliable otherwise offsets can be shaky
  // trying to simulate jumping inside a registered func
  __asm__ volatile(".globl hijack\nhijack:");
  win();
}

struct widget {
  char name[16];
  void (*on_click)(void);
};

int main(void) {
  GUARD_ENTER();
  guard_register(greet);
  guard_seal();

  struct widget w;
  w.on_click = greet;

  void *target = attacker_lookup("hijack");

  memcpy(w.name, &target, sizeof(target));
  memcpy(&w.on_click, &target, sizeof(target));

  GUARD_ICALL(w.on_click)(); // blocked by Guard

  printf("on_click returned normally\n");
  GUARD_RETURN(0);
}
