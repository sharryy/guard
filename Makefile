CC      := gcc
WARN    := -Wall -Wextra
STD     := -std=gnu11
DEBUG   := -g -O0

# Flags that keep the attacks from being masked by other mitigations.
# Do NOT use these for libguard itself.
ATTACK_HARDEN := -fno-stack-protector -no-pie -fcf-protection=none -rdynamic

# Flags the shadow stack relies on.
SS_FLAGS := -fno-omit-frame-pointer -fno-optimize-sibling-calls -falign-functions=16

CFLAGS  := $(STD) $(WARN) $(DEBUG) $(SS_FLAGS)
LDLIBS  := -ldl

BUILD   := build
LIB     := $(BUILD)/guard.o

# Benign tests: same output with and without Guard.
BENIGN  := callbacks api_demo constructor_sequence robust_shared robust_threads robust_jmps
# Attack tests: hijack when plain, blocked when guarded.
ATTACK  := fptr_overwrite fptr_midfunc fork_icall ret_overwrite 
#ATTACK  := fptr_overwrite ret_overwrite
BENCH	:= bench_fibonacci bench_ackermann bench_qsort

MUST_ABORT := abort_register_after_seal deep_recursion abort_stale_jmp fine_grained

.PHONY: all test clean
all: $(addprefix $(BUILD)/,$(BENIGN)) \
     $(addprefix $(BUILD)/,$(addsuffix .plain,$(ATTACK))) \
     $(addprefix $(BUILD)/,$(addsuffix .guard,$(ATTACK))) \
     $(addprefix $(BUILD)/,$(MUST_ABORT)) \
	 $(addprefix $(BUILD)/,$(addsuffix .plain,$(BENCH))) \
	 $(addprefix $(BUILD)/,$(addsuffix .guard,$(BENCH)))

$(BUILD):
	mkdir -p $(BUILD)

$(LIB): libguard/guard.c libguard/guard.h | $(BUILD)
	$(CC) $(CFLAGS) -Ilibguard -c $< -o $@

# Benign (guarded) test binaries.
$(BUILD)/%: testcases/%.c $(LIB) | $(BUILD)
	$(CC) $(CFLAGS) $(ATTACK_HARDEN) -Ilibguard -Itestcases $< $(LIB) -o $@ $(LDLIBS)

# Attack binaries, plain: macros disabled, no libguard logic -> hijack.
$(BUILD)/%.plain: testcases/%.c | $(BUILD)
	$(CC) $(CFLAGS) $(ATTACK_HARDEN) -DGUARD_DISABLE -Ilibguard -Itestcases \
	    $< libguard/guard.c -o $@ $(LDLIBS)

# Attack binaries, guarded.
$(BUILD)/%.guard: testcases/%.c $(LIB) | $(BUILD)
	$(CC) $(CFLAGS) $(ATTACK_HARDEN) -Ilibguard -Itestcases $< $(LIB) -o $@ $(LDLIBS)

test: all
	@./run_tests.sh

bench: all
	@./run_bench.sh

clean:
	rm -rf $(BUILD) *.guard.c
