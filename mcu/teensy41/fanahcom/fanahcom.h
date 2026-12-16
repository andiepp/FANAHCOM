// FANAHCOM on the Teensy 4.1: what the engine's side (fanahcom_main.cpp) and the Forth side (forth.cpp) share.
#ifndef FANAHCOM_H
#define FANAHCOM_H

#include <Arduino.h>
#include <LittleFS.h>

// the engine's registers, between two frames (fanahcom_main.cpp)
void write_reg(uint32_t a, uint64_t d);
uint64_t read_reg(uint32_t a);

extern LittleFS_Program fs;
extern uint8_t patch[];                                // the startup patch's staging buffer (0x40000 bytes)
extern bool fs_ok;
uint32_t crc32(const uint8_t *p, uint32_t n);
enum { OK = 0, BAD_CRC = 1, UNKNOWN = 2, BAD_LENGTH = 3, BAD_ADDRESS = 4, FLASH_FAILED = 5 };

// the Forth side (forth.cpp)
void forth_setup();                                    // after the startup patch: the stored names, the core
void forth_loop();                                     // the core's time slice, its input and output
void forth_byte(uint8_t b);                            // a byte of terminal input (link.c)
int forth_idle();                                      // between two service requests
void names_message(const uint8_t *p, uint32_t n);      // command 0x0B
void names_clear_stored();                             // the startup patch is cleared: its names too
void answer(uint8_t cmd, uint8_t status);              // a FANACOM answer with its status (fanahcom_main.cpp)

// Breadcrumbs (Teensy's CrashReport, kept through a reset) and the watchdog: a firmware that stops for 4 s
// resets itself, and its next start reports where it was (the request "crash", and the terminal at start-up).
// 1 the loop's step, 2 the FANACOM command, 3 the last register write, 4 the last read, 5 the Forth side's step,
// 6 the core's program counter; bit 31 set while a step runs.
#include <CrashReport.h>
#define TRACE(n, v) CrashReport.breadcrumb((n), (v))
extern char crash_text[];
uint32_t stream_samples();                             // the stream's ring: samples, and where (fanahcom_main.cpp)
bool stream_in_psram();                              // the last start's crash report ("" for none)

#endif
