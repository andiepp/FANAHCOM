/* The HF32 simulator in the Pico 2 W's firmware (hf32sim.h): its rings, no register file (the link goes to the
   engine through forth.cpp's callbacks), and the real time for ms@ and us@. The input ring is the terminal's only
   one: FANAHCOM's Forth window keeps at most 16 KB waiting in it. */
#include <stdint.h>
#define HF32_RX_SIZE   32768u
#define HF32_TX_SIZE   4096u
#define HF32_LINK_REGS 1u
extern unsigned long millis(void);
extern unsigned long micros(void);
#define HF32_MS_NOW()  ((uint32_t)millis())
#define HF32_US_NOW()  ((uint32_t)micros())
