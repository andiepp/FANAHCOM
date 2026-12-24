/* The register machine (mcu/engine/machine.c, copied as machine_c.h) in RAM: core 1 runs its frames, and core 0
   holds the frame lock while it reads or writes a register. */
/* O3: 1 to 4 % faster frames than the sketch's O2, but no loop may become a call of memset or memcpy (flash) */
#pragma GCC optimize("O3", "no-tree-loop-distribute-patterns")
#include "machine.h"
#include <string.h>
#include "ram_code.h"
void m_frame(ac_machine_t *m) RAM("m_frame");
void m_write(ac_machine_t *m, uint32_t a, uint64_t d) RAM("m_write");
uint64_t m_read(const ac_machine_t *m, uint32_t a) RAM("m_read");
void m_input(ac_machine_t *m, int n, uint16_t result) RAM("m_input");
int m_pin(const ac_machine_t *m, int k) RAM("m_pin");
uint16_t m_dac(const ac_machine_t *m, int c) RAM("m_dac");
uint16_t m_led(const ac_machine_t *m, int j) RAM("m_led");
static void capture(ac_machine_t *m) RAM("m_capture");
static void arm(ac_machine_t *m, int mode) RAM("m_arm");
static void element(ac_machine_t *m, int bank, int i, uint64_t d) RAM("m_element");
static void gains_into(ac_machine_t *m, int bank, int unit) RAM("m_gains");
#define memset ram_memset
#include "machine_c.h"
