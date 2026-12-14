/* robust.c - library targets, setjmp/longjmp and threads together. */
#define _GNU_SOURCE
#include "../libguard/guard.h"
#include <dlfcn.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

static void jump_back(jmp_buf env) {
  GUARD_ENTER();
  GUARD_LONG_JMP(env, 1); // skips this frame's return
  GUARD_RETURN_VOID();
}

static void *worker(void *arg) {
  GUARD_ENTER();
  size_t *len = arg;
  size_t (*p_strlen)(const char *) = strlen;
  jmp_buf env;

  if (GUARD_SET_JMP(env) == 0)
    jump_back(env);

  *len = GUARD_ICALL(p_strlen)("guard"); // library call after the jump
  GUARD_RETURN(NULL);
}

int main(void) {
  GUARD_ENTER();
  guard_register(worker);
  guard_seal();

  int (*p_puts)(const char *) =
      (int (*)(const char *))dlsym(RTLD_DEFAULT, "puts");
  if (p_puts == NULL) {
    fprintf(stderr, "dlsym: %s\n", dlerror());
    GUARD_RETURN(1);
  }

  pthread_t t1, t2;
  size_t len1 = 0, len2 = 0;
  if (pthread_create(&t1, NULL, worker, &len1) != 0 ||
      pthread_create(&t2, NULL, worker, &len2) != 0) {
    fprintf(stderr, "pthread_create failed\n");
    GUARD_RETURN(1);
  }
  if (pthread_join(t1, NULL) != 0 || pthread_join(t2, NULL) != 0) {
    fprintf(stderr, "pthread_join failed\n");
    GUARD_RETURN(1);
  }

  printf("len1=%zu len2=%zu\n", len1, len2);
  GUARD_ICALL(p_puts)("robust: ok");
  GUARD_RETURN(0);
}
