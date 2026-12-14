#define _GNU_SOURCE
#include "guard.h"
#include <elf.h>
#include <link.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define FINE_GRAIN_HASH_BITS 10
#define MAX_FINE_GRAIN_SLOTS (1u << FINE_GRAIN_HASH_BITS)

#define HASH_BITS 15
#define MAX_SLOTS (1u << HASH_BITS)

#define NUMBER_OF_PAGES 64
#define MAX_JMP_SLOTS 64

extern char __executable_start[]; // .text segment start
extern char _etext[];

typedef struct {
  uintptr_t env;
  uintptr_t ret_addr;
  int depth;
} jmp_entry_t;

typedef struct {
  void *caller;
  void *callee;
} fine_grained_slot_t;

static uint8_t *bm;
static uintptr_t bm_size;
static uintptr_t *hash_set;
static fine_grained_slot_t *fine_grained_set;

_Thread_local static int top = 0;
_Thread_local static uintptr_t *stack;
_Thread_local static jmp_entry_t jmp_table[MAX_JMP_SLOTS];

static long page_size;
static int sealed = 0;
static int hash_size;
static int fine_grained_set_size;

static pthread_key_t stack_key;
static pthread_once_t stack_once = PTHREAD_ONCE_INIT;

/**
 * @see
 * https://probablydance.com/2018/06/16/fibonacci-hashing-the-optimization-that-the-world-forgot-or-a-better-alternative-to-integer-modulo/
 */
static int get_hash_slot(const void *addr) {
  return ((uintptr_t)addr * 0x9E3779B97F4A7C15ULL) >> (64 - HASH_BITS);
}

static int outside_text_segment(uintptr_t offset) {
  return offset >= (uintptr_t)(_etext - __executable_start);
}

static int get_fine_grained_slot(const void *caller, const void *callee) {
  uintptr_t caller_hash = (uintptr_t)caller * 0x9E3779B97F4A7C15ULL;
  uintptr_t callee_hash = (uintptr_t)callee * 0xBF58476D1CE4E5B9ULL;
  // XORing because addition is commutative and edges are directional
  // A -> B != B -> A
  // XOR is not commutative
  return (caller_hash ^ callee_hash) >> (64 - FINE_GRAIN_HASH_BITS);
}

static void free_shadow_stack(void *region) {
  if (munmap(region, (NUMBER_OF_PAGES + 2) * page_size) == -1) {
    perror("free shadow stack munmap.");
  }

  stack = NULL;
  top = 0;
}

static void make_ss_key(void) {
  int err = pthread_key_create(&stack_key, free_shadow_stack);

  if (err != 0) {
    fprintf(stderr, "pthread_key_create: %s\n", strerror(err));
    abort();
  }
}

static ElfW(Addr) adjust_dyn_ptr(ElfW(Addr) ptr, ElfW(Addr) base) {
  return ptr < base ? base + ptr : ptr;
}

static void insert_hash_slot(int slot, void *addr) {
  unsigned int cnt = 0;

  do {
    int idx = (slot + cnt) & (MAX_SLOTS - 1);
    uintptr_t target = *(hash_set + idx);

    if ((void *)target == NULL) {
      *(hash_set + idx) = (uintptr_t)addr;
      break;
    }

    cnt++;
  } while (cnt < MAX_SLOTS);

  if (cnt >= MAX_SLOTS) {
    fprintf(stderr, "symbol table full \n");
    abort();
  }
}

/**
 * DT_GNU_HASH has no symbol count, so walk it to find the highest index.
 *
 * @see https://flapenguin.me/elf-dt-gnu-hash
 */
static ElfW(Word) count_gnu_hash_symbols(const ElfW(Word) * gnu_hash) {
  ElfW(Word) nbuckets = gnu_hash[0];
  ElfW(Word) symoffset = gnu_hash[1];
  ElfW(Word) bloom_size = gnu_hash[2];

  // bloom words are pointer sized, not 32 bits
  const ElfW(Addr) *bloom = (const ElfW(Addr) *)(gnu_hash + 4);
  const ElfW(Word) *buckets = (const ElfW(Word) *)(bloom + bloom_size);
  const ElfW(Word) *chains = buckets + nbuckets;

  ElfW(Word) last = 0;

  for (ElfW(Word) i = 0; i < nbuckets; i++) {
    if (*(buckets + i) > last) {
      last = *(buckets + i);
    }
  }

  // no hashed symbols at all
  if (last < symoffset) {
    return symoffset;
  }

  // follow the last chain to its end
  while ((*(chains + (last - symoffset)) & 1) == 0) {
    last++;
  }

  return last + 1;
}

/**
 * @see
 * https://stackoverflow.com/questions/15779185/how-to-list-on-the-fly-all-the-functions-symbols-available-in-c-code-on-a-linux
 */
static int collect_shared_symbols(struct dl_phdr_info *info, size_t size,
                                  void *data) {
  ElfW(Dyn) *dyn = NULL;
  ElfW(Sym) *symbol = NULL;
  ElfW(Word) *hash = NULL;
  ElfW(Word) *gnu_hash = NULL;

  const char *strtab = NULL;
  ElfW(Word) sym_cnt = 0;

  for (size_t i = 0; i < info->dlpi_phnum; i++) {
    if (info->dlpi_phdr[i].p_type == PT_DYNAMIC) {
      dyn = (ElfW(Dyn) *)(info->dlpi_addr + info->dlpi_phdr[i].p_vaddr);
      while (dyn->d_tag != DT_NULL) {
        ElfW(Addr) ptr = dyn->d_un.d_ptr;
        if (dyn->d_tag == DT_SYMTAB) {
          symbol = (ElfW(Sym) *)adjust_dyn_ptr(ptr, info->dlpi_addr);
        } else if (dyn->d_tag == DT_STRTAB) {
          strtab = (const char *)adjust_dyn_ptr(ptr, info->dlpi_addr);
        } else if (dyn->d_tag == DT_HASH) {
          hash = (ElfW(Word) *)adjust_dyn_ptr(ptr, info->dlpi_addr);
        } else if (dyn->d_tag == DT_GNU_HASH) {
          gnu_hash = (ElfW(Word) *)adjust_dyn_ptr(ptr, info->dlpi_addr);
        }
        dyn++;
      }

      // DT_HASH stores the count directly (nchain), DT_GNU_HASH doesn't
      if (hash) {
        sym_cnt = hash[1];
      } else if (gnu_hash) {
        sym_cnt = count_gnu_hash_symbols(gnu_hash);
      }

      if (sym_cnt && symbol && strtab) {
        for (ElfW(Word) j = 0; j < sym_cnt; j++) {
          ElfW(Sym) *s = &symbol[j];
          if (ELF64_ST_TYPE(s->st_info) == STT_FUNC &&
              s->st_shndx != SHN_UNDEF) {
            void *addr = (void *)(info->dlpi_addr + s->st_value);
            int slot = get_hash_slot(addr);
            insert_hash_slot(slot, addr);
          } else if (ELF64_ST_TYPE(s->st_info) == STT_GNU_IFUNC) {
            // collect actual "resolved" function based on CPU
            void *addr = dlsym(RTLD_DEFAULT, (strtab + s->st_name));
            if (addr != NULL) {
              int slot = get_hash_slot(addr);
              insert_hash_slot(slot, addr);
            }
          }
        }
      }
    }
  }

  (void)size;
  (void)data;
  return 0;
}

static int probe_shared_libraries(const void *addr) {
  unsigned int cnt = 0;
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

static void init_fine_grained_set(void) {
  fine_grained_set_size = MAX_FINE_GRAIN_SLOTS * sizeof(fine_grained_slot_t);

  fine_grained_set = mmap(NULL, fine_grained_set_size, PROT_READ | PROT_WRITE,
                          MAP_PRIVATE | MAP_ANON, -1, 0);

  if (fine_grained_set == MAP_FAILED) {
    perror("fine-grained set mmap");
    abort();
  }
}

static void init_shadow_stack(void) {
  void *region = mmap(NULL, (NUMBER_OF_PAGES + 2) * page_size, PROT_NONE,
                      MAP_PRIVATE | MAP_ANON, -1, 0);

  if (region == MAP_FAILED) {
    perror("shadow stack mmap");
    abort();
  }

  int res = mprotect((char *)region + page_size, page_size * NUMBER_OF_PAGES,
                     PROT_READ | PROT_WRITE);

  if (res == -1) {
    perror("shadow stack mprotect");
    abort();
  }

  int err = pthread_once(&stack_once, make_ss_key);

  if (err != 0) {
    fprintf(stderr, "pthread_once: %s\n", strerror(err));
    abort();
  }

  err = pthread_setspecific(stack_key, region);

  if (err != 0) {
    fprintf(stderr, "pthread_setspecific: %s\n", strerror(err));
    abort();
  }

  stack = (uintptr_t *)((char *)region + page_size);
}

void *guard_save_jmp(jmp_buf env) {
  int updated = 0;
  int first_empty_slot = -1;
  int first_stale_slot = -1;

  uintptr_t addr = top >= 1 ? *(stack + (top - 1)) : 0;

  // since jmp calls can be fairly rare, linear probe would be better and faster
  // than hashing or something
  for (size_t i = 0; i < MAX_JMP_SLOTS; i++) {
    if (jmp_table[i].env == (uintptr_t)env) {
      jmp_table[i].depth = top;
      jmp_table[i].ret_addr = addr;
      updated = 1;
    } else if (jmp_table[i].env == (uintptr_t)NULL && first_empty_slot == -1) {
      first_empty_slot = i;
    } else if (jmp_table[i].depth > top && first_stale_slot == -1) {
      first_stale_slot = i;
    }
  }

  if (updated == 0 && first_empty_slot == -1 && first_stale_slot == -1) {
    fprintf(stderr, "jmp table full\n");
    abort();
  }

  if (updated == 0) {
    int idx = first_empty_slot != -1 ? first_empty_slot : first_stale_slot;

    jmp_table[idx].env = (uintptr_t)env;
    jmp_table[idx].depth = top;
    jmp_table[idx].ret_addr = addr;
  }

  return env;
}

_Noreturn void guard_long_jmp(jmp_buf env, int value, const char *file,
                              int line) {
  jmp_entry_t *entry = NULL;

  for (size_t i = 0; i < MAX_JMP_SLOTS; i++) {
    if (jmp_table[i].env == (uintptr_t)env) {
      entry = &jmp_table[i];
      break;
    }
  }

  if (entry == NULL || entry->depth > top) {
    guard_violation("invalid jump", env, file, line);
  }

  uintptr_t addr = entry->depth >= 1 ? *(stack + (entry->depth - 1)) : 0;

  if (addr != 0 && entry->ret_addr != addr) {
    guard_violation("frame hijacking", (void *)addr, file, line);
  }

  top = entry->depth;

  longjmp(env, value);
}

__attribute__((constructor(101))) static void guard_init(void) {
  uintptr_t sgmt_size = (uintptr_t)(_etext - __executable_start);

  bm_size = (sgmt_size / 128) + 1;
  hash_size = MAX_SLOTS * sizeof(uintptr_t);
  page_size = sysconf(_SC_PAGE_SIZE);

  if (page_size <= 0) {
    perror("sysconf page size");
    abort();
  }

  bm = mmap(NULL, bm_size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1,
            0);

  if (bm == MAP_FAILED) {
    perror("cfi mmap");
    abort();
  }

  init_shadow_stack();

  hash_set = mmap(NULL, hash_size, PROT_READ | PROT_WRITE,
                  MAP_PRIVATE | MAP_ANON, -1, 0);

  if (hash_set == MAP_FAILED) {
    perror("hashset mmap");
    abort();
  }

  init_fine_grained_set();

  dl_iterate_phdr(collect_shared_symbols, NULL);
}

void guard_register(void *fn) {
  uintptr_t offset = (char *)fn - __executable_start;

  if (sealed == 1) {
    guard_violation("register after seal", fn, __FILE__, __LINE__);
  }

  if (outside_text_segment(offset)) {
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

void guard_register_edge(void *caller, void *callee) {
  if (sealed == 1) {
    guard_violation("register after seal", caller, __FILE__, __LINE__);
  }

  if ((uintptr_t)caller == 0 || (uintptr_t)callee == 0) {
    guard_violation("invalid ptr", caller, __FILE__, __LINE__);
  }

  uintptr_t caller_offset = (char *)caller - __executable_start;
  uintptr_t callee_offset = (char *)callee - __executable_start;

  if (outside_text_segment(caller_offset) || (caller_offset % 16 != 0)) {
    guard_violation("invalid caller", caller, __FILE__, __LINE__);
  }

  if (!outside_text_segment(callee_offset)) {
    guard_register((void *)callee); // register callee as valid coarse target.
  } else {
    if (!probe_shared_libraries(callee)) {
      guard_violation("invalid address", callee, __FILE__, __LINE__);
    }
  }

  fine_grained_slot_t *entry = NULL;
  unsigned int cnt = 0;
  int slot = get_fine_grained_slot(caller, callee);

  do {
    int idx = (slot + cnt) & (MAX_FINE_GRAIN_SLOTS - 1);
    entry = &fine_grained_set[idx];

    if ((uintptr_t)entry->callee == 0 && (uintptr_t)entry->caller == 0) {
      entry->caller = caller;
      entry->callee = callee;
      break;
    } else {
      if ((uintptr_t)entry->callee == (uintptr_t)callee &&
          (uintptr_t)entry->caller == (uintptr_t)caller) {
        break;
      }
    }

    cnt++;
  } while (cnt < MAX_FINE_GRAIN_SLOTS);

  if (cnt >= MAX_FINE_GRAIN_SLOTS) {
    fprintf(stderr, "fine-grained set full.\n");
    abort();
  }
}

int guard_is_valid_edge(const void *caller, const void *callee) {
  if ((uintptr_t)caller == 0 || (uintptr_t)callee == 0) {
    return 0;
  }

  fine_grained_slot_t *entry = NULL;
  unsigned int cnt = 0;
  int slot = get_fine_grained_slot(caller, callee);

  do {
    int idx = (slot + cnt) & (MAX_FINE_GRAIN_SLOTS - 1);
    entry = &fine_grained_set[idx];

    if ((uintptr_t)entry->caller == 0 && (uintptr_t)entry->callee == 0) {
      return 0;
    } else {
      if ((uintptr_t)caller == (uintptr_t)entry->caller &&
          (uintptr_t)callee == (uintptr_t)entry->callee) {
        return 1;
      }
    }

    cnt++;
  } while (cnt < MAX_FINE_GRAIN_SLOTS);

  return 0;
}

void guard_seal(void) {
  int res = mprotect(bm, bm_size, PROT_READ);

  if (res != 0) {
    perror("mprotect");
    abort();
  }

  res = mprotect(hash_set, hash_size, PROT_READ);

  if (res == -1) {
    perror("hash-set mprotect");
    abort();
  }

  res = mprotect(fine_grained_set, fine_grained_set_size, PROT_READ);

  if (res == -1) {
    perror("fine-grain hash-set mprotect");
    abort();
  }

  sealed = 1;
}

int guard_is_valid(const void *addr) {
  if (addr == NULL) {
    return 0;
  }

  uintptr_t offset = (char *)addr - __executable_start;

  if (outside_text_segment(offset)) {
    return probe_shared_libraries(addr);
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
  if (stack == NULL) {
    init_shadow_stack();
  }

  long capacity = (page_size * NUMBER_OF_PAGES) / sizeof(uintptr_t);

  if (top >= capacity) {
    fprintf(stderr, "guard: shadow stack overflow (%ld frames) at %p\n",
            capacity, ret);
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
