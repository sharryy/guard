#include "../libguard/guard.h"
#include <stdio.h>
#include <string.h>

int main(void) {
  int (*ptr1)(const char *) = puts;
  size_t (*ptr2)(const char *) = strlen;
  int (*ptr3)(const char *, const char *) = strcmp;
  int (*ptr4)(const char *, ...) = printf;

  GUARD_ICALL(ptr1);
  GUARD_ICALL(ptr2);
  GUARD_ICALL(ptr3);
  GUARD_ICALL(ptr4);
}
