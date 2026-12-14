#include "../libguard/guard.h"
#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

pthread_barrier_t barrier;

void foo() {
  GUARD_ENTER();
  printf("^_^\n");
  GUARD_RETURN_VOID();
}

void foo2() {
  GUARD_ENTER();
  printf("-_-\n");
  GUARD_RETURN_VOID();
}

void foo3() {
  GUARD_ENTER();
  printf("<_>\n");
  GUARD_RETURN_VOID();
}

void *worker3(void *args) {
  GUARD_ENTER();
  (void)args;
  pthread_barrier_wait(&barrier);
  foo3();
  GUARD_RETURN((void *)1);
}

void *worker2(void *args) {
  GUARD_ENTER();
  (void)args;
  pthread_barrier_wait(&barrier);
  foo2();
  GUARD_RETURN((void *)1);
}

void *worker(void *args) {
  GUARD_ENTER();
  (void)args;
  pthread_barrier_wait(&barrier);
  foo();
  GUARD_RETURN((void *)1);
}

int main(void) {
  GUARD_ENTER();
  pthread_t t1, t2, t3;

  if (pthread_barrier_init(&barrier, NULL, 3) != 0) {
    fprintf(stderr, "pthread_barrier_init failed\n");
    GUARD_RETURN(1);
  }

  if (pthread_create(&t1, NULL, worker, NULL) != 0 ||
      pthread_create(&t2, NULL, worker2, NULL) != 0 ||
      pthread_create(&t3, NULL, worker3, NULL) != 0) {
    fprintf(stderr, "pthread_create failed\n");
    GUARD_RETURN(1);
  }

  if (pthread_join(t1, NULL) != 0 || pthread_join(t2, NULL) != 0 ||
      pthread_join(t3, NULL) != 0) {
    fprintf(stderr, "pthread_join failed\n");
    GUARD_RETURN(1);
  }

  if (pthread_barrier_destroy(&barrier) != 0) {
    fprintf(stderr, "pthread_barrier_destroy failed\n");
    GUARD_RETURN(1);
  }

  GUARD_RETURN(0);
}
