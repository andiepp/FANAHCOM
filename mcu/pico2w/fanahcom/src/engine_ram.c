/* The C engine (mcu/engine/engine.c, copied as engine_c.h) with its frame code and sine table in RAM. */
/* O3: 1 to 4 % faster frames than the sketch's O2, but no loop may become a call of memset or memcpy (flash) */
#pragma GCC optimize("O3", "no-tree-loop-distribute-patterns")
#include "engine.h"
#include <string.h>
#include "ram_code.h"
#define AC_SINE_STORAGE static __attribute__((section(".data.ac_sine")))   /* else gcc sees it is never written: flash */
void ac_frame(ac_engine_t *e) RAM("ac_frame");
int64_t ac_mul_shr34(int64_t a, int64_t b) RAM("ac_mul");
void ac_set_mode(ac_engine_t *e, int mode) RAM("ac_set_mode");
void ac_switch(ac_engine_t *e, ac_bank_t *b) RAM("ac_switch");
void ac_bank_update(ac_bank_t *b) RAM("ac_bank_update");
void ac_start_repetitive(ac_engine_t *e, int64_t ic, int64_t op) RAM("ac_rep");
void ac_start_single(ac_engine_t *e, int64_t ic, int64_t op) RAM("ac_single");
static void start_sequence(ac_engine_t *e, int s, int64_t ic, int64_t op) RAM("ac_sequence");
static int next_mode(ac_engine_t *e) RAM("ac_next");
static void pass_ic(ac_engine_t *e) RAM("ac_ic");
static void pass_algebraic(ac_engine_t *e) RAM("ac_alg");
static void pass_semi_implicit(ac_engine_t *e) RAM("ac_op");
#define memset ram_memset
#define memcpy ram_memcpy
#include "engine_c.h"
