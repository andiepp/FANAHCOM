/* FANAHCOM - the analog machine's side of the firmware: FANACOM's commands (design 3.5) */
#ifndef ANALOG_H
#define ANALOG_H
#include <stdint.h>

/* the hello's number and the Forth side's text (main.c: banner, version answer) both come from these two */
#define ANALOG_FIRMWARE_MAJOR  2
#define ANALOG_FIRMWARE_MINOR  3
#define ANALOG_FIRMWARE  (((uint32_t)ANALOG_FIRMWARE_MAJOR << 16) | ANALOG_FIRMWARE_MINOR)     /* 2.3: PmodAD1/DA2 (owner in the pg line); 2.2: the board's ID; 2.1: the Pmod I2S2 words; 2.0: release 1.0 */

/* The board the program is built for (design/pynq-z2.md): build_sw.tcl defines FANAHCOM_BOARD 1 for
 * the TUL PYNQ-Z2; without it the program is the Arty Z7-20's. The hello's last byte and the version
 * answer's "board" line tell the IDE and the Forth window. */
#ifndef FANAHCOM_BOARD
#define FANAHCOM_BOARD   0
#endif
#if FANAHCOM_BOARD == 1
#define BOARD_NAME       "pynq-z2"
#else
#define BOARD_NAME       "arty-z7-20"
#endif

/* the port's output for an answer: the whole message, never split by Forth's bytes (main.c) */
void port_message(const uint8_t *m, uint32_t n);

void analog_init(void);                  /* after flash_init: runs the stored startup patch */
void analog_message(uint8_t cmd, const uint8_t *p, uint32_t n);
void analog_refuse(uint8_t cmd, uint8_t status);
void analog_drain(void);                 /* the stream's FIFO into the ring: call whenever waiting */
uint32_t analog_owner(void);             /* the owner register 0xF060: who has JA and JB (design/pmod-ad1-da2.md 4.1) */

/* FANAHCOM (design 3.6): the IDE's name table for the Forth cores (command 0x0B) */
#define NAMES_MAX  8192u
void names_load(const uint8_t *t, uint32_t n);   /* main.c: into the NAMES buffer of every running core */
const uint8_t *analog_names(uint32_t *n);        /* what a starting core gets: the IDE's last table, else
                                                   the stored one (with a startup patch); 0: none */

#endif
