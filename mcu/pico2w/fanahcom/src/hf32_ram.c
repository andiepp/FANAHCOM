/* The HF32 simulator (mcu/forth/hf32sim.c, copied as hf32sim_c.h) with its instruction path in RAM. */
#include "hf32sim.h"
#include "ram_code.h"
void hf32_step(hf32_t *m) RAM("hf32_step");
uint32_t hf32_run(hf32_t *m, uint32_t count) RAM("hf32_run");
static uint32_t rd32(hf32_t *m, uint32_t a) RAM("hf32_rd32");
static void store(hf32_t *m, uint32_t a, uint32_t v, int byte) RAM("hf32_store");
static void consumed(hf32_t *m, uint32_t t) RAM("hf32_consumed");
static uint32_t io_read(hf32_t *m, uint32_t k) RAM("hf32_io_read");
#include "hf32sim_c.h"
