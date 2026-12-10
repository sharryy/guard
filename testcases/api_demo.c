#include "../libguard/guard.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

extern char __executable_start[];
extern char _etext[];

int add(int a, int b) { return a + b; }

int sub(int a, int b) { return a + b; }

int main(void) {
  int stack_var = 2;

  printf("start: %p\n", __executable_start);
  printf("end: %p\n", _etext);
  printf("size of .text segment: %p\n", (char *)(_etext - __executable_start));

  guard_register(add);
  guard_register(__executable_start);
  guard_seal();

  assert(guard_is_valid(add) != 0);               // Valid Registration
  assert(guard_is_valid(sub) == 0);               // Un-registered
  assert(guard_is_valid((char *)add + 0x2) == 0); // Mis-Aligned Address
  assert(guard_is_valid((char *)printf) == 0);    // Invalid Address
  assert(guard_is_valid((char *)__executable_start) != 0); // Inclusive Start
  assert(guard_is_valid((char *)NULL) == 0);               // Null
  assert(guard_is_valid((char *)&stack_var) == 0);         // stack variable
  assert(guard_is_valid((char *)(((uintptr_t)_etext) & ~0xf)) == 0);
  assert(guard_is_valid((char *)(((uintptr_t)_etext + 15) & ~0xf)) == 0);

  printf("final offset: %p\n", (char *)(((uintptr_t)_etext + 15) & ~0xf));
  printf("before final: %p\n", (char *)(((uintptr_t)_etext) & ~0xf));
}
