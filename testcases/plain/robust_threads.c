#include <pthread.h>
#include <stdio.h>
#include <unistd.h>

pthread_barrier_t barrier;

void foo() {
  printf("^_^\n");
  return;
}

void foo2() {
  printf("-_-\n");
  return;
}

void foo3() {
  printf("<_>\n");
  return;
}

void *worker3(void *args) {
  (void)args;
  pthread_barrier_wait(&barrier);
  foo3();
  return (void *)1;
}

void *worker2(void *args) {
  (void)args;
  pthread_barrier_wait(&barrier);
  foo2();
  return (void *)1;
}

void *worker(void *args) {
  (void)args;
  pthread_barrier_wait(&barrier);
  foo();
  return (void *)1;
}

int main(void) {
  pthread_t t1, t2, t3;

  if (pthread_barrier_init(&barrier, NULL, 3) != 0) {
    fprintf(stderr, "pthread_barrier_init failed\n");
    return 1;
  }

  if (pthread_create(&t1, NULL, worker, NULL) != 0 ||
      pthread_create(&t2, NULL, worker2, NULL) != 0 ||
      pthread_create(&t3, NULL, worker3, NULL) != 0) {
    fprintf(stderr, "pthread_create failed\n");
    return 1;
  }

  if (pthread_join(t1, NULL) != 0 || pthread_join(t2, NULL) != 0 ||
      pthread_join(t3, NULL) != 0) {
    fprintf(stderr, "pthread_join failed\n");
    return 1;
  }

  if (pthread_barrier_destroy(&barrier) != 0) {
    fprintf(stderr, "pthread_barrier_destroy failed\n");
    return 1;
  }

  return 0;
}
