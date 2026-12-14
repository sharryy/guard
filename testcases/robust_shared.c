#define _GNU_SOURCE
#include "../libguard/guard.h"
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

int main(void) {
  GUARD_ENTER();

  int (*ptr1)(const char *) = puts;
  size_t (*ptr2)(const char *) = strlen; // IFUNC in glibc
  int (*ptr3)(const char *, const char *) = strcmp;
  int (*ptr4)(const char *, ...) = printf;
  int (*ptr5)(const char *) = (int (*)(const char *))dlsym(RTLD_DEFAULT, "puts");

  if (ptr5 == NULL) {
    fprintf(stderr, "dlsym: %s\n", dlerror());
    GUARD_RETURN(1);
  }

  GUARD_ICALL(ptr1)("hello, world");
  GUARD_ICALL(ptr4)("len=%zu strcmp=%d\n", GUARD_ICALL(ptr2)("guard"), GUARD_ICALL(ptr3)("a", "a"));
  GUARD_ICALL(ptr5)("dynamic loaders");

  GUARD_RETURN(0);
}
