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

extern char __executable_start[]; // .text segment start
extern char _etext[];

uint8_t *bitmap;
uintptr_t bitmap_size;

static int sealed = 0;

__attribute__((constructor)) static void guard_init(void) {
  uintptr_t segment_size = (uintptr_t)(_etext - __executable_start);

  // 16-byte alignment + 8 slots share a byte
  bitmap_size = (segment_size / 128) + 1;

  bitmap = mmap(NULL, bitmap_size, PROT_READ | PROT_WRITE,
                MAP_PRIVATE | MAP_ANON, -1, 0);

  if (bitmap == MAP_FAILED) {
    perror("mmap");
    return;
  }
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

  bitmap[byte] |= (1 << bit);
}

void guard_seal(void) {
  int res = mprotect(bitmap, bitmap_size, PROT_READ);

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

  return (bitmap[byte] >> bit) & 1;
}

_Noreturn void guard_violation(const char *what, const void *addr,
                               const char *file, int line) {
  fprintf(stderr, "guard: %s violation at %s:%d (target %p)\n", what, file,
          line, addr);
  abort();
}

void guard_ss_push(void *ret) {
  // TODO: push onto an mmap'ed shadow stack which is surrounded by PROT_NONE
  // guard pages.
  (void)ret;
}

void guard_ss_check_pop(void *ret, const char *file, int line) {
  // TODO: compare with the top, then either pop or report a CFI violation.
  (void)ret;
  (void)file;
  (void)line;
}
