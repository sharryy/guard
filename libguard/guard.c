#define _GNU_SOURCE
#include "guard.h"
#include <elf.h>
#include <link.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define MAX_SLOTS 8192
#define NUMBER_OF_PAGES 64

extern char __executable_start[]; // .text segment start
extern char _etext[];

static uint8_t *bm;
static uintptr_t bm_size;
static uint64_t *hash_set;

static int sealed = 0;
static uintptr_t *stack;
static int top = 0;
static long page_size;

/**
 * @see
 * https://probablydance.com/2018/06/16/fibonacci-hashing-the-optimization-that-the-world-forgot-or-a-better-alternative-to-integer-modulo/
 */
int get_hash_slot(const void *addr) {
  return ((uintptr_t)addr * 0x9E3779B97F4A7C15) >> (64 - 13);
}

/**
 * @see
 * https://stackoverflow.com/questions/15779185/how-to-list-on-the-fly-all-the-functions-symbols-available-in-c-code-on-a-linux
 */
int callback(struct dl_phdr_info *info, size_t size, void *data) {
  ElfW(Dyn) *dyn = NULL;
  ElfW(Sym) *symbol = NULL;
  ElfW(Word) *hash = NULL;

  const char *strtab = NULL;
  ElfW(Word) sym_cnt = 0;

  for (size_t i = 0; i < info->dlpi_phnum; i++) {
    if (info->dlpi_phdr[i].p_type == PT_DYNAMIC) {
      dyn = (ElfW(Dyn) *)(info->dlpi_addr + info->dlpi_phdr[i].p_vaddr);
      while (dyn->d_tag != DT_NULL) {
        ElfW(Addr) ptr = dyn->d_un.d_ptr;
        if (dyn->d_tag == DT_SYMTAB) {
          symbol = ptr < info->dlpi_addr ? (ElfW(Sym) *)(info->dlpi_addr + ptr)
                                         : (ElfW(Sym) *)ptr;
        } else if (dyn->d_tag == DT_STRTAB) {
          strtab = ptr < info->dlpi_addr ? (const char *)(info->dlpi_addr + ptr)
                                         : (const char *)ptr;
        } else if (dyn->d_tag == DT_HASH) {
          hash = ptr < info->dlpi_addr ? (ElfW(Word) *)(info->dlpi_addr + ptr)
                                       : (ElfW(Word) *)(ptr);
          sym_cnt = hash[1];
        }
        dyn++;
      }

      if (hash && symbol && strtab) {
        for (ElfW(Word) j = 0; j < sym_cnt; j++) {
          ElfW(Sym) *s = &symbol[j];
          if (ELF64_ST_TYPE(s->st_info) == STT_FUNC &&
              s->st_shndx != SHN_UNDEF) {
            void *addr = (void *)(info->dlpi_addr + s->st_value);
            int slot = get_hash_slot(addr);
            int cnt = 0;

            do {
              int idx = (slot + cnt) & (MAX_SLOTS - 1);
              uintptr_t target = *(hash_set + idx);

              if ((void *)target == NULL) {
                *(hash_set + idx) = (uintptr_t)addr;
                break;
              } else {
                cnt++;
              }
            } while (cnt < MAX_SLOTS);

          } else if (ELF64_ST_TYPE(s->st_info) == STT_GNU_IFUNC) {
            void *addr = dlsym(RTLD_DEFAULT, (strtab + s->st_name));
            int slot = get_hash_slot(addr);
            int cnt = 0;

            do {
              int idx = (slot + cnt) & (MAX_SLOTS - 1);
              uintptr_t target = *(hash_set + idx);

              if ((void *)target == NULL) {
                *(hash_set + idx) = (uintptr_t)addr;
                break;
              } else {
                cnt++;
              }
            } while (cnt < MAX_SLOTS);
          }
        }
      }
    }
  }

  (void)size;
  (void)data;
  return 0;
}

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

  hash_set = mmap(NULL, MAX_SLOTS * sizeof(uint64_t), PROT_READ | PROT_WRITE,
                  MAP_PRIVATE | MAP_ANON, -1, 0);

  if (hash_set == MAP_FAILED) {
    perror("hashset mmap");
    return;
  }

  dl_iterate_phdr(callback, NULL);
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

  if (res != 0) {
    perror("mprotect");
    return;
  }

  res = mprotect(hash_set, MAX_SLOTS * sizeof(uint64_t), PROT_READ);

  if (res == -1) {
    perror("hash-set mprotect");
    return;
  }

  sealed = 1;
}

int guard_is_valid(const void *addr) {
  if (addr == NULL) {
    return 0;
  }

  uintptr_t offset = (char *)addr - __executable_start;

  if (offset >= (uintptr_t)(_etext - __executable_start)) {
    int cnt = 0;
    int slot = get_hash_slot(addr);

    do {
      int idx = (slot + cnt) & (MAX_SLOTS - 1);
      uintptr_t target = *(hash_set + idx);

      if (target == (uintptr_t)addr) {
        return 1;
      } else if ((void *)target == NULL) {
        return 0;
      } else {
        cnt++;
      }
    } while (cnt < MAX_SLOTS);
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
