/*
 * guard.c - Guard runtime library.
 *
 * Every function below is a stub. Implement them in Part 1.
 */
#include "guard.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <sys/mman.h>
#include <unistd.h>

#define NUMBER_OF_PAGES 64

extern char __executable_start[]; // .text segment start
extern char _etext[];

static uint8_t *bm;
static uintptr_t bm_size;

static int sealed = 0;
static uintptr_t *stack;
static int top = 0;
static long page_size;

__attribute__((constructor(101))) static void guard_init(void) {
  uintptr_t sgmt_size = (uintptr_t)(_etext - __executable_start);

  // 16-byte alignment + 8 slots share a byte
  bm_size = (sgmt_size / 128) + 1;

  bm = mmap(NULL, bm_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1,
            0);

  if (bm == MAP_FAILED) {
    perror("cfi mmap");
    return;
  }

  page_size = sysconf(_SC_PAGE_SIZE);

  // one guard page each side
  void *region = mmap(NULL, (NUMBER_OF_PAGES + 2) * page_size, PROT_NONE,
                      MAP_PRIVATE | MAP_ANON, -1, 0);

  if (region == MAP_FAILED) {
    perror("shadow stack mmap");
    return;
  }

  int res = mprotect((char *)region + page_size, page_size * NUMBER_OF_PAGES,
                     PROT_READ | PROT_WRITE);

  if (res == -1) {
    perror("shadow stack mprotect");
    return;
  }

  stack = (uintptr_t *)((char *)region + page_size);
}

void guard_register(void *fn) {
  uintptr_t offset = (char *)fn - __executable_start;

  if (sealed == 1) {
    guard_violation("register after seal", fn, __FILE__, __LINE__);
  }

  if (offset >= (uintptr_t)(_etext - __executable_start)) {
    guard_violation("invalid address", fn, __FILE__, __LINE__);
  }

  if (offset % 16 != 0) {
    guard_violation("misaligned address", fn, __FILE__, __LINE__);
  }

  uintptr_t slot = offset / 16;
  unsigned int byte = slot / 8;
  unsigned char bit = slot % 8;

  bm[byte] |= (1 << bit);
}

void guard_seal(void) {
  int res = mprotect(bm, bm_size, PROT_READ);

  sealed = 1;

  if (res != 0) {
    perror("mprotect");
    return;
  }
}

int guard_is_valid(const void *addr) {
  if (addr == NULL) {
    return 0;
  }

  uintptr_t offset = (char *)addr - __executable_start;

  if (offset >= (uintptr_t)(_etext - __executable_start)) {
    return 0;
  }

  if (offset % 16 != 0) {
    return 0;
  }

  uintptr_t slot = offset / 16;
  unsigned int byte = slot / 8;
  unsigned char bit = slot % 8;

  return (bm[byte] >> bit) & 1;
}

_Noreturn void guard_violation(const char *what, const void *addr,
                               const char *file, int line) {
  fprintf(stderr, "guard: %s violation at %s:%d (target %p)\n", what, file,
          line, addr);
  abort();
}

void guard_ss_push(void *ret) {
  long capacity = (page_size * NUMBER_OF_PAGES) / sizeof(uintptr_t);

  if (top >= capacity) {
    fprintf(stderr, "stack-over-flow at %p\n", ret);
    abort();
  }

  *(stack + top) = (uintptr_t)ret;
  top++;
}

void guard_ss_check_pop(void *ret, const char *file, int line) {
  if (top <= 0) {
    guard_violation("stack underflow", ret, file, line);
  }

  uintptr_t pop = *(stack + (top - 1));
  top--;

  if (pop != (uintptr_t)ret) {
    guard_violation("backward edge", ret, file, line);
  }
}
