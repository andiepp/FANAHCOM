// FANAHCOM on the Raspberry Pi Pico 2 W: what the engine's side (fanahcom_main.cpp) and the Forth side (forth.cpp) share.
#ifndef FANAHCOM_H
#define FANAHCOM_H

#include <Arduino.h>
#include <hardware/flash.h>

enum { OK = 0, BAD_CRC = 1, UNKNOWN = 2, BAD_LENGTH = 3, BAD_ADDRESS = 4, FLASH_FAILED = 5, USB_ONLY = 6 };   // FANACOM's status codes (analog.c)

// The flash below the package's last sector. All of it is written by core 0 with its interrupts off, while core 1
// computes from RAM; a header goes in last, so what did not arrive whole is none.
#define SOURCE_DATA  0x3A0000u                 // the saved source, two places of 64 KB: a new one never overwrites the old
#define SOURCE_HEAD  0x3C0000u                 // their headers, a sector each
#define WIFI_FLASH   0x3C2000u                 // the WiFi network, one page (wifi.cpp)
#define PATCH_FLASH  0x3D0000u                 // the startup patch: header sector, then 60 KB of records
#define NAMES_FLASH  0x3E0000u                 // its name table: header sector, then 8 KB

static inline const uint8_t *flash_at(uint32_t at) { return (const uint8_t *)(XIP_BASE + at); }
void flash_erase(uint32_t at);                         // one sector
void flash_page(uint32_t at, const uint8_t *page);     // 256 bytes from RAM, their sector erased
uint32_t crc32(const uint8_t *p, uint32_t n);

// the engine's registers, between two frames
void write_reg(uint32_t a, uint64_t d);
uint64_t read_reg(uint32_t a);
bool patch_stored();

// the port: USB, or the WiFi connection while one is open; what comes over USB closes that
uint32_t port_room();                                  // bytes it takes at once
void port_write(const uint8_t *p, uint32_t n);         // waits for the PC, a second at most (WiFi: 3 s)
uint32_t port_patience();                              // ms without room after which Forth's output is lost
void port_opened();                                    // a new connection: nothing half received is left

// WiFi (wifi.cpp)
#define WIFI_PORT 47200
#define BUSY_MS   3000u                                // a PC heard from in this time keeps the board
void wifi_setup();
void wifi_loop(bool usb_busy);
bool wifi_open();
void wifi_close();
uint32_t wifi_read(uint8_t *p, uint32_t most);
uint32_t wifi_room();
void wifi_write(const uint8_t *p, uint32_t n);
uint32_t wifi_status(uint8_t *o);
int wifi_set(const uint8_t *p, uint32_t n);
int wifi_forget();
void answer(uint8_t cmd, uint8_t status);              // a FANACOM answer with its status

// the Forth side (forth.cpp)
#define FIRMWARE_VERSION "4.3"
void forth_setup();                                    // after the startup patch: the stored names, the core
void forth_loop();                                     // the core's time slice, its input and output
void forth_byte(uint8_t b);                            // a byte of terminal input (link.c)
int forth_idle();                                      // between two service requests
void names_message(const uint8_t *p, uint32_t n);      // command 0x0B
void names_clear_stored();                             // the startup patch is cleared: its names too

#endif
