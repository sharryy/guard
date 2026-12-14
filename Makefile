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
BENIGN  := callbacks api_demo constructor_sequence robust robust_shared robust_threads robust_jmps
# Attack tests: hijack when plain, blocked when guarded.
ATTACK  := fptr_overwrite fptr_midfunc fork_icall ret_overwrite 
#ATTACK  := fptr_overwrite ret_overwrite
BENCH	:= bench_fibonacci bench_ackermann bench_qsort

MUST_ABORT := abort_register_after_seal abort_invalid_registration deep_recursion abort_stale_jmp fine_grained

# Bypass tests: known limitation, the hijack succeeds even when guarded.
BYPASS  := bypass bypass2

.PHONY: all test guardcc-test clean
all: $(addprefix $(BUILD)/,$(BENIGN)) \
     $(addprefix $(BUILD)/,$(addsuffix .plain,$(ATTACK))) \
     $(addprefix $(BUILD)/,$(addsuffix .guard,$(ATTACK))) \
     $(addprefix $(BUILD)/,$(MUST_ABORT)) \
	 $(addprefix $(BUILD)/,$(addsuffix .plain,$(BENCH))) \
	 $(addprefix $(BUILD)/,$(addsuffix .guard,$(BENCH))) \
     $(addprefix $(BUILD)/,$(addsuffix .plain,$(BYPASS))) \
     $(addprefix $(BUILD)/,$(addsuffix .guard,$(BYPASS)))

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

# Part 1/3 suite (hand-instrumented) and Part 2 suite (guardcc on the plain
# copies in testcases/plain). Both always run; fail if either fails.
test: all
	@./run_tests.sh; r1=$$?; echo; ./run_guardcc_tests.sh; r2=$$?; \
	    [ $$r1 -eq 0 ] && [ $$r2 -eq 0 ]

# Part 2 only. Needs python3 + rewriter/requirements.txt.
guardcc-test:
	@./run_guardcc_tests.sh

bench: all
	@./run_bench.sh

clean:
	rm -rf $(BUILD) *.guard.c testcases/*.guard.c testcases/plain/*.guard.c
