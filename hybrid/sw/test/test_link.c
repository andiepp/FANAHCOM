/*
 * FANAHCOM - link.c on the PC (design 3.5): which incoming bytes are FANACOM's messages and which
 * the Forth terminal's. The Forth side here is a model of main.c's: SOH starts a request line that
 * ends at LF; a line "store n" is followed by n payload bytes; between them it is idle.
 *   hybrid/sw/test/run_tests.ps1
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "link.h"

#define GAP 50                                   /* ms */

static uint8_t forth[4096];
static int nforth;
static struct { uint8_t cmd; uint32_t n; uint8_t p[16]; } msgs[128];
static int nmsgs;
static struct { uint8_t cmd, status; } refusals[16];
static int nrefusals;
static int failures, checks;

/* the Forth side's request state */
static enum { TERM, LINE, PAYLOAD } mode;
static char line[64];
static int line_len, payload_left;

static void on_forth(uint8_t b)
{
    forth[nforth++] = b;
    switch (mode) {
    case TERM:
        if (b == 0x01) { mode = LINE; line_len = 0; }
        break;
    case LINE:
        if (b == '\n') {
            line[line_len] = 0;
            mode = TERM;
            if (!strncmp(line, "store ", 6) && atoi(line + 6) > 0) {
                payload_left = atoi(line + 6);
                mode = PAYLOAD;
            }
        } else if (line_len < 63) {
            line[line_len++] = (char)b;
        }
        break;
    case PAYLOAD:
        if (--payload_left == 0)
            mode = TERM;
        break;
    }
}

static int on_idle(void) { return mode == TERM; }

static void on_message(uint8_t cmd, const uint8_t *p, uint32_t n)
{
    msgs[nmsgs].cmd = cmd;
    msgs[nmsgs].n = n;
    memcpy(msgs[nmsgs].p, p, n < 16 ? n : 16);
    nmsgs++;
}

static void on_refuse(uint8_t cmd, uint8_t status)
{
    refusals[nrefusals].cmd = cmd;
    refusals[nrefusals].status = status;
    nrefusals++;
}

static const struct link_ops ops = { on_forth, on_idle, on_message, on_refuse };
static uint64_t now;

static void start(void)
{
    nforth = nmsgs = nrefusals = 0;
    mode = TERM;
    now = 1000;
    link_init(&ops, GAP);
}

static void feed(const uint8_t *b, int n)
{
    for (int k = 0; k < n; k++)
        link_byte(b[k], now++);                 /* 1 ms apart: well inside the gap */
    link_poll(now);
}

static void text(const char *s) { feed((const uint8_t *)s, (int)strlen(s)); }

static void pause_ms(int ms)
{
    now += (uint64_t)ms;
    link_poll(now);
}

/* a FANACOM message: 0xA5, cmd, length, payload, CRC */
static int message(uint8_t *m, uint8_t cmd, const uint8_t *p, uint16_t n)
{
    m[0] = LINK_SOF;
    m[1] = cmd;
    m[2] = (uint8_t)n;
    m[3] = (uint8_t)(n >> 8);
    memcpy(m + 4, p, n);
    uint16_t c = link_crc16(m + 1, n + 3u);
    m[4 + n] = (uint8_t)c;
    m[5 + n] = (uint8_t)(c >> 8);
    return n + 6;
}

static void check(int ok, const char *what)
{
    checks++;
    if (!ok) {
        failures++;
        printf("FAIL  %s\n", what);
    }
}

static int forth_is(const uint8_t *b, int n) { return nforth == n && !memcmp(forth, b, (size_t)n); }
static int forth_text(const char *s) { return forth_is((const uint8_t *)s, (int)strlen(s)); }

int main(void)
{
    uint8_t m[64], all[256];
    int n, n2;

    /* the CRC: FANACOM's (CRC-16/CCITT-FALSE of "123456789" is 0x29B1) */
    check(link_crc16((const uint8_t *)"123456789", 9) == 0x29B1, "CRC-16/CCITT-FALSE");

    start();
    text("1 2 + .\r\n");
    check(forth_text("1 2 + .\r\n") && nmsgs == 0, "plain text goes to Forth");

    start();
    n = message(m, 0x01, 0, 0);
    feed(m, n);
    check(nmsgs == 1 && msgs[0].cmd == 0x01 && msgs[0].n == 0 && nforth == 0, "a hello at power-up");

    /* FANAHCOM's name table, command 0x0B, is a message too; 0x0C is not */
    start();
    {
        uint8_t t[17] = { 0, 'N', 'A', 'M', 'S' };
        n = message(m, 0x0B, t, 17);
        feed(m, n);
        check(nmsgs == 1 && msgs[0].cmd == 0x0B && msgs[0].n == 17 && nforth == 0, "a name table (0x0B)");
    }
    start();
    {
        const uint8_t b[3] = { LINK_SOF, 0x0C, 'x' };
        feed(b, 3);
        check(nmsgs == 0 && forth_is(b, 3), "0xA5 0x0C is Forth text");
    }

    start();
    text(": sq dup * ;\n");
    uint8_t w[10] = { 0x05, 0x00, 0x00, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x00 };
    n = message(m, 0x02, w, 10);
    feed(m, n);
    check(forth_text(": sq dup * ;\n") && nmsgs == 1 && msgs[0].cmd == 0x02 && msgs[0].n == 10
          && !memcmp(msgs[0].p, w, 10), "text, then a write right after it");

    /* UTF-8: "å" is C3 A5; LF (0x0A, a command code) after it must stay text */
    start();
    const uint8_t utf[] = { '.', '"', ' ', 0xC3, 0xA5, '\n', 'x', 0xC3, 0xA5, 0x01, 0x02, '"', '\n' };
    feed(utf, sizeof utf);
    check(forth_is(utf, sizeof utf) && nmsgs == 0 && nrefusals == 0, "UTF-8 text with 0xA5 passes whole");

    /* a lone 0xA5 (Latin-1 "¥" typed) after a space: held, then Forth's after the pause */
    start();
    const uint8_t yen[] = { ' ', 0xA5 };
    feed(yen, 2);
    check(nforth == 1, "a lone 0xA5 waits for the next byte");
    pause_ms(GAP + 1);
    check(forth_is(yen, 2) && nmsgs == 0, "and goes to Forth after the pause");

    start();
    const uint8_t ax[] = { ' ', 0xA5, 'x', 0xA5, 0xA5, '\n' };
    feed(ax, sizeof ax);
    check(forth_is(ax, sizeof ax) && nmsgs == 0, "0xA5 before text, 0xA5 0xA5: all Forth's");

    /* two messages back to back (the first one's CRC may end above 0x7F) */
    start();
    for (int k = 0; k < 50; k++) {
        uint8_t p[2] = { (uint8_t)k, (uint8_t)(k * 37) };
        n = message(all, 0x03, p, 2);
        n2 = message(all + n, 0x04, (const uint8_t *)"\xA5\xA5\x01\x00", 4);
        feed(all, n + n2);
    }
    if (nmsgs != 100 || nforth || nrefusals) printf("  %d messages, %d Forth bytes, %d refused\n", nmsgs, nforth, nrefusals);
    check(nmsgs == 100 && nforth == 0 && nrefusals == 0, "100 messages back to back");

    /* a wrong CRC: refused with status 1, the text after it still Forth's */
    start();
    n = message(m, 0x03, (const uint8_t *)"\x10\x00", 2);
    m[n - 1] ^= 0x55;
    feed(m, n);
    text("words\n");
    check(nrefusals == 1 && refusals[0].cmd == 0x03 && refusals[0].status == LINK_BAD_CRC
          && nmsgs == 0 && forth_text("words\n"), "a wrong CRC is refused");

    start();
    const uint8_t big[] = { 0xA5, 0x06, 0xFF, 0xFF };
    feed(big, 4);
    n = message(m, 0x01, 0, 0);
    feed(m, n);
    check(nrefusals == 1 && refusals[0].status == LINK_BAD_LENGTH && nmsgs == 1, "a length above 65000 is refused");

    /* inside a SOH request line and a store payload, 0xA5 and its commands are Forth's */
    start();
    n = message(m, 0x01, 0, 0);
    uint8_t req[80];
    int r = 0;
    req[r++] = 0x01;
    memcpy(req + r, "store 8 1234ABCD on\n", 20); r += 20;
    memcpy(req + r, m, (size_t)n); r += n;                     /* 6 bytes of the payload */
    req[r++] = 0xC3; req[r++] = 0xA5;                          /* its last two */
    feed(req, r);
    check(nmsgs == 0 && forth_is(req, r) && mode == TERM, "a store payload with message-like bytes");
    feed(m, n);                                                /* right after the payload */
    check(nmsgs == 1 && nforth == r, "a message right after a payload that ended above 0x7F");

    /* a message that stops arriving is dropped; after the pause text is Forth's */
    start();
    n = message(m, 0x02, w, 10);
    feed(m, 7);
    pause_ms(GAP + 1);
    text("ok\n");
    check(nmsgs == 0 && nrefusals == 0 && forth_text("ok\n"), "a message cut short is dropped");

    /* the pause also counts when the next byte comes late: a 0xA5 after a UTF-8 byte and a pause */
    start();
    const uint8_t late[] = { 0xC3 };
    feed(late, 1);
    pause_ms(GAP + 1);
    n = message(m, 0x01, 0, 0);
    feed(m, n);
    check(nmsgs == 1 && nforth == 1, "a message after a pause, whatever came before");

    /* a whole 65000-byte payload */
    start();
    static uint8_t huge[65010];
    huge[0] = 0xA5; huge[1] = 0x06; huge[2] = 0xE8; huge[3] = 0xFD;           /* 65000 */
    for (int k = 0; k < 65000; k++) huge[4 + k] = (uint8_t)(k * 7);
    uint16_t c = link_crc16(huge + 1, 65003);
    huge[65004] = (uint8_t)c; huge[65005] = (uint8_t)(c >> 8);
    feed(huge, 65006);
    check(nmsgs == 1 && msgs[0].n == 65000 && nforth == 0, "the largest message");

    printf("%s: %d checks, %d failed\n", failures ? "FAIL" : "PASS", checks, failures);
    return failures != 0;
}
