/* FANAHCOM - the serial port's incoming bytes (design 3.5, link.h) */
#include "link.h"

static const struct link_ops *ops;
static uint64_t gap;
static enum { IDLE, HELD, MESSAGE } state;
static uint8_t rx[LINK_MAX_PAYLOAD + 8];
static uint32_t got, need;
static uint64_t last;                        /* the time of the last byte */
static int boundary = 1;                     /* a 0xA5 now may start a message */

uint16_t link_crc16(const uint8_t *p, uint32_t n)
{
    uint16_t c = 0xFFFF;
    while (n--) {
        c ^= (uint16_t)(*p++) << 8;
        for (int k = 0; k < 8; k++)
            c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
    }
    return c;
}

void link_init(const struct link_ops *o, uint64_t g)
{
    ops = o;
    gap = g;
    state = IDLE;
    got = need = 0;
    last = 0;
    boundary = 1;
}

/* a byte for the terminal; a request that ends with it makes a boundary as well */
static void to_forth(uint8_t b)
{
    int busy = !ops->forth_idle();
    ops->forth(b);
    boundary = b < 0x80 || (busy && ops->forth_idle());
}

static void idle_byte(uint8_t b)
{
    if (b == LINK_SOF && boundary && ops->forth_idle())
        state = HELD;
    else
        to_forth(b);
}

void link_byte(uint8_t b, uint64_t now)
{
    if (now - last > gap) {                  /* a pause: whatever was under way is over */
        if (state == HELD)
            to_forth(LINK_SOF);
        state = IDLE;
        if (ops->forth_idle())
            boundary = 1;
    }
    last = now;

    switch (state) {
    case IDLE:
        idle_byte(b);
        return;
    case HELD:
        if (b >= 0x01 && b <= LINK_MAX_COMMAND) {
            rx[0] = LINK_SOF;
            rx[1] = b;
            got = 2;
            need = 4;
            state = MESSAGE;
            return;
        }
        state = IDLE;
        to_forth(LINK_SOF);                  /* text after all: ends below 0x80 only if b does */
        idle_byte(b);
        return;
    case MESSAGE:
        rx[got++] = b;
        if (got == 4) {
            uint32_t len = rx[2] | (uint32_t)rx[3] << 8;
            if (len > LINK_MAX_PAYLOAD) {
                ops->refuse(rx[1], LINK_BAD_LENGTH);
                state = IDLE;
                boundary = 1;
                return;
            }
            need = 4 + len + 2;
        }
        if (got == need) {
            uint32_t len = need - 6;
            state = IDLE;
            boundary = 1;
            if (link_crc16(rx + 1, len + 3) != (rx[4 + len] | (uint16_t)rx[5 + len] << 8))
                ops->refuse(rx[1], LINK_BAD_CRC);
            else
                ops->message(rx[1], rx + 4, len);
        }
        return;
    }
}

void link_poll(uint64_t now)
{
    if (state == IDLE || now - last <= gap)
        return;
    if (state == HELD)                       /* a lone 0xA5 (typed, or Latin-1 text): Forth's */
        to_forth(LINK_SOF);
    state = IDLE;                            /* a message that stopped arriving is dropped */
    if (ops->forth_idle())
        boundary = 1;
}
