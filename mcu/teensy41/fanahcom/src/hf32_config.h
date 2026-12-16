/* The HF32 simulator on the Teensy 4.1's firmware (hf32sim.h): its rings, no register file (the link goes to
   the engine through forth.cpp's callbacks), and the real time for ms@ and us@. */
#include <stdint.h>
#define HF32_RX_SIZE   4096u
#define HF32_TX_SIZE   4096u
#define HF32_LINK_REGS 1u
extern volatile uint32_t systick_millis_count;     /* the Teensy core's millisecond count */
extern uint32_t micros(void);
#define HF32_MS_NOW()  systick_millis_count
#define HF32_US_NOW()  micros()
