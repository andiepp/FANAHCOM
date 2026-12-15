/* FANAHCOM - the analog machine's side of the firmware: FANACOM's commands (design 3.5) */
#ifndef ANALOG_H
#define ANALOG_H
#include <stdint.h>

#define ANALOG_FIRMWARE  0x00020001u     /* 2.1: FANAHCOM with the Pmod I2S2 words; 2.0: release 1.0 */

/* the port's output for an answer: the whole message, never split by Forth's bytes (main.c) */
void port_message(const uint8_t *m, uint32_t n);

void analog_init(void);                  /* after flash_init: runs the stored startup patch */
void analog_message(uint8_t cmd, const uint8_t *p, uint32_t n);
void analog_refuse(uint8_t cmd, uint8_t status);
void analog_drain(void);                 /* the stream's FIFO into the ring: call whenever waiting */

/* FANAHCOM (design 3.6): the IDE's name table for the Forth cores (command 0x0B) */
#define NAMES_MAX  8192u
void names_load(const uint8_t *t, uint32_t n);   /* main.c: into the NAMES buffer of every running core */
const uint8_t *analog_names(uint32_t *n);        /* what a starting core gets: the IDE's last table, else
                                                   the stored one (with a startup patch); 0: none */

#endif
