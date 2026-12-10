/*
 * guard.c - Guard runtime library.
 *
 * Every function below is a stub. Implement them in Part 1.
 */
#include "guard.h"

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

#include <sys/mman.h>

extern char __executable_start[]; // .text segment start
extern char _etext[];

uint8_t *bitmap;
uintptr_t bitmap_size;

__attribute__((constructor)) static void guard_init(void)
{
	uintptr_t segment_size = (uintptr_t)(_etext - __executable_start);
	
	bitmap_size = ((segment_size / 16) / 8); // 16-byte alignment + 8 slots share a byte

    bitmap = mmap(NULL, bitmap_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);

    if (bitmap == MAP_FAILED) {
    	perror("mmap");
     	return;
    }
}

void guard_register(void *fn)
{
	uintptr_t offset = (char*)fn - __executable_start;

	if (offset >=(uintptr_t)(_etext - __executable_start)) {
		printf("invalid address\n");
		abort(); // simply abort for now
	}

	if (offset % 16 != 0) {
		printf("misaligned address\n");
		abort(); // abort for now.
	}

	uintptr_t slot = offset / 16;
	unsigned int byte = slot / 8;
	unsigned char bit = slot % 8;

    bitmap[byte] |= (1 << bit);
}

void guard_seal(void)
{
	int res = mprotect(bitmap, bitmap_size, PROT_READ);

	if (res != 0) {
		perror("mprotect");
		return;
	}
}

int guard_is_valid(const void *addr)
{
	uintptr_t offset = (char*)addr - __executable_start;

	if (offset >= (uintptr_t)(_etext - __executable_start)) {
		printf("invalid address\n");
		abort(); // simply abort for now
	}

	if (offset % 16 != 0) {
		printf("misaligned address\n");
		abort(); // abort for now.
	}

	uintptr_t slot = offset / 16;
	unsigned int byte = slot / 8;
	unsigned char bit = slot % 8;

    return (bitmap[byte] >> bit) & 1;
}

_Noreturn void guard_violation(const char *what, const void *addr,
                               const char *file, int line)
{
    fprintf(stderr, "guard: %s violation at %s:%d (target %p)\n", what, file, line, addr);
    abort();
}

void guard_ss_push(void *ret)
{
    // TODO: push onto an mmap'ed shadow stack which is surrounded by PROT_NONE guard pages.
    (void)ret;
}

void guard_ss_check_pop(void *ret, const char *file, int line)
{
    // TODO: compare with the top, then either pop or report a CFI violation.
    (void) ret;
    (void) file;
    (void) line;
}
