/* The Teensy firmware's choices for the C engine (engine.c includes this when it is there). */
#ifndef AC_CONFIG_H
#define AC_CONFIG_H
/* the generators' sine table in RAM (DTCM), not in the flash behind the cache */
#define AC_SINE_STORAGE static
#endif
