#include <setjmp.h>
#include <stdio.h>

jmp_buf env;

void c() {
  longjmp(env, 2);
  return;
}

void b() {
  c();
  printf("<_>\n");
  return;
}

void a() {
  b();
  printf("-_-\n");
  return;
}

void d() {
  printf("^_^\n");
  return;
}

int main(void) {
  if (setjmp(env) == 0)
    a();
  else
    printf("back to main\n");
  return 0;
}
