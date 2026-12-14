/* FANAHCOM - the QSPI flash (16 MB, design 3.5). Every function returns 1 when it worked. */
#ifndef FLASH_H
#define FLASH_H
#include <stdint.h>

#define FLASH_SECTOR   0x10000u
#define FLASH_SOURCE0  0xE00000u     /* core 0's saved Forth source: one sector */
#define FLASH_SOURCE1  0xE10000u     /* core 1's */
#define FLASH_NAMES    0xE20000u     /* FANAHCOM: the startup patch's name table: one sector */
#define FLASH_PATCH    0xF00000u     /* the analog machine's startup patch: up to 1 MB */

int flash_init(void);
int flash_erase(uint32_t address, uint32_t length);              /* every 64 KB sector the range touches */
int flash_program(uint32_t address, const uint8_t *data, uint32_t length);
int flash_read(uint32_t address, uint8_t *data, uint32_t length);

#endif
