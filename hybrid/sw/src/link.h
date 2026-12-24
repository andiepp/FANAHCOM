/*
 * FANAHCOM - the serial port's incoming bytes (design 3.5): FANACOM's messages apart from the Forth
 * terminal. No board headers: hybrid/sw/test builds it on the PC.
 *
 * A byte 0xA5 starts a FANACOM message when the Forth side is between two requests, the byte before
 * it was below 0x80, ended a message or a request, or came more than LINK_GAP ago, and the byte after
 * it is a FANACOM command. Otherwise both bytes go to the Forth terminal.
 */
#ifndef LINK_H
#define LINK_H
#include <stdint.h>

#define LINK_SOF          0xA5u
/* a board can set its own LINK_MAX_PAYLOAD (little RAM) and LINK_MAX_COMMAND in link_config.h beside this file */
#if defined(__has_include)
#if __has_include("link_config.h")
#include "link_config.h"
#endif
#endif
#ifndef LINK_MAX_COMMAND
#define LINK_MAX_COMMAND  0x0Bu               /* FANACOM's commands 0x01 .. 0x0A, FANAHCOM's names 0x0B */
#endif
#ifndef LINK_MAX_PAYLOAD
#define LINK_MAX_PAYLOAD  65000u
#endif
#define LINK_BAD_CRC      1u                  /* FANACOM's status codes */
#define LINK_BAD_LENGTH   3u

struct link_ops {
    void (*forth)(uint8_t b);                                     /* a byte of terminal input */
    int  (*forth_idle)(void);                                     /* between two requests */
    void (*message)(uint8_t cmd, const uint8_t *p, uint32_t n);   /* a whole FANACOM message */
    void (*refuse)(uint8_t cmd, uint8_t status);                  /* one with a bad CRC or length */
};

/* gap: the time units of a pause that ends a message under way or releases a held 0xA5 (50 ms) */
void link_init(const struct link_ops *ops, uint64_t gap);
void link_byte(uint8_t b, uint64_t now);
void link_poll(uint64_t now);              /* call often: the pauses end there */

uint16_t link_crc16(const uint8_t *p, uint32_t n);    /* CRC-16/CCITT-FALSE, FANACOM's */

#endif
