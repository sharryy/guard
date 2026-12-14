/*
 * guard.h - Guard: source-level control-flow integrity for C.
 *
 * This header is included by every instrumented source file.
 * The macros below are pass-through placeholders: replace them with
 * real implementations.
 *
 * Building with -DGUARD_DISABLE turns every macro into a no-op, so the
 * same instrumented source also builds without libguard (the "plain"
 * build used to show that attacks succeed without protection).
 */
#include <setjmp.h>

#ifndef GUARD_H
#define GUARD_H

/* ------------------------------------------------------------------ */
/* Valid call target table                                            */
/* ------------------------------------------------------------------ */

/* Add fn to the table of valid indirect call targets.
 * Calling this after guard_seal() terminates the process. */
void guard_register(void *fn);

/* Register a caller and callee edge both*/
void guard_register_edge(void *caller, void *callee);

/* Make the table immutable (read-only). */
void guard_seal(void);

/* Return nonzero if addr is the start of a registered function. O(1). */
int guard_is_valid(const void *addr);

/* Is there a edge between caller and callee */
int guard_is_valid_edge(const void *caller, const void *callee);

/* ------------------------------------------------------------------ */
/* Violations                                                         */
/* ------------------------------------------------------------------ */

/* Report a CFI violation on stderr and abort(). Never returns. */
_Noreturn void guard_violation(const char *what, const void *addr,
                               const char *file, int line);

/* ------------------------------------------------------------------ */
/* Shadow stack                                                       */
/* ------------------------------------------------------------------ */

/* Push a return address onto the shadow stack. */
void guard_ss_push(void *ret);

/* Compare ret with the top of the shadow stack and pop it.
 * A mismatch is a violation. */
void guard_ss_check_pop(void *ret, const char *file, int line);

/** Save the setjmp entry for later comparison */
void guard_save_jmp(jmp_buf env);

/** Restore the save entry and adjust shadow stack depth and then jmp */
_Noreturn void guard_long_jmp(jmp_buf env, int value, const char *file,
                              int line);

/* ------------------------------------------------------------------ */
/* Instrumentation macros                                             */
/* ------------------------------------------------------------------ */

#ifdef GUARD_DISABLE

#define GUARD_ICALL(fp) (fp)
#define GUARD_ICALL_FROM(caller, callee) ((void)(caller), (callee))
#define GUARD_ENTER() ((void)0)
#define GUARD_RETURN(expr) return (expr)
#define GUARD_RETURN_VOID() return
#define GUARD_SET_JMP(env) (setjmp(env))
#define GUARD_LONG_JMP(env, value) (longjmp(env, value))

#else

#define GUARD_ICALL(fp)                                                        \
  ({                                                                           \
    __typeof__(&*(fp)) __fp = (fp);                                            \
    if (!guard_is_valid(__fp))                                                 \
      guard_violation("indirect call", __fp, __FILE__, __LINE__);              \
    __fp;                                                                      \
  })

#define GUARD_ICALL_FROM(caller, callee)                                       \
  ({                                                                           \
    __typeof__(&*(caller)) __caller = (caller);                                \
    __typeof__(&*(callee)) __callee = (callee);                                \
    if (!guard_is_valid_edge(__caller, __callee))                              \
      guard_violation("indirect call", __callee, __FILE__, __LINE__);          \
    __callee;                                                                  \
  })

#define GUARD_ENTER()                                                          \
  ({                                                                           \
    void *__ret = __builtin_extract_return_addr(__builtin_return_address(0));  \
    guard_ss_push(__ret);                                                      \
  })

#define GUARD_RETURN(expr)                                                     \
  return ({                                                                    \
    __auto_type __expr = (expr);                                               \
    void *__ret = __builtin_extract_return_addr(__builtin_return_address(0));  \
    guard_ss_check_pop(__ret, __FILE__, __LINE__);                             \
    __expr;                                                                    \
  })

#define GUARD_RETURN_VOID()                                                    \
  return ({                                                                    \
    void *__ret = __builtin_extract_return_addr(__builtin_return_address(0));  \
    guard_ss_check_pop(__ret, __FILE__, __LINE__);                             \
  })

#define GUARD_SET_JMP(env)                                                     \
  ({                                                                           \
    guard_save_jmp(env);                                                       \
    setjmp(env);                                                               \
  })

#define GUARD_LONG_JMP(env, value)                                             \
  ({ guard_long_jmp(env, value, __FILE__, __LINE__); })

#endif /* GUARD_DISABLE */

#endif /* GUARD_H */
