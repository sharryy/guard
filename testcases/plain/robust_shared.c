#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

int main(void) {

  int (*ptr1)(const char *) = puts;
  size_t (*ptr2)(const char *) = strlen; // IFUNC in glibc
  int (*ptr3)(const char *, const char *) = strcmp;
  int (*ptr4)(const char *, ...) = printf;
  int (*ptr5)(const char *) = (int (*)(const char *))dlsym(RTLD_DEFAULT, "puts");

  if (ptr5 == NULL) {
    fprintf(stderr, "dlsym: %s\n", dlerror());
    return 1;
  }

  ptr1("hello, world");
  ptr4("len=%zu strcmp=%d\n", ptr2("guard"), ptr3("a", "a"));
  ptr5("dynamic loaders");

  return 0;
}
