/* robust.c - library targets, setjmp/longjmp and threads together. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdio.h>
#include <string.h>

static void jump_back(jmp_buf env) {
  longjmp(env, 1); // skips this frame's return
  return;
}

static void *worker(void *arg) {
  size_t *len = arg;
  size_t (*p_strlen)(const char *) = strlen;
  jmp_buf env;

  if (setjmp(env) == 0)
    jump_back(env);

  *len = p_strlen("guard"); // library call after the jump
  return NULL;
}

int main(void) {
  int (*puts_real)(const char *) =
      (int (*)(const char *))dlsym(RTLD_DEFAULT, "puts");

  if (puts_real == NULL) {
    fprintf(stderr, "dlsym: %s\n", dlerror());
    return 1;
  }

  pthread_t t1, t2;
  size_t len1 = 0, len2 = 0;
  if (pthread_create(&t1, NULL, worker, &len1) != 0 ||
      pthread_create(&t2, NULL, worker, &len2) != 0) {
    fprintf(stderr, "pthread_create failed\n");
    return 1;
  }
  if (pthread_join(t1, NULL) != 0 || pthread_join(t2, NULL) != 0) {
    fprintf(stderr, "pthread_join failed\n");
    return 1;
  }

  printf("len1=%zu len2=%zu\n", len1, len2);
  puts_real("robust: ok");
  return 0;
}
