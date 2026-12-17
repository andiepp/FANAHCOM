/*
 * FANAHCOM - the analog machine's side of the ARM program (design 3.5): FANACOM's firmware 1.1 as
 * a part. main.c gives it the messages that link.c took out of the serial port and sends its answers
 * whole (port_message). Commands, format, stream and startup patch as in FANACOM:
 *
 * A message, both ways:  0xA5, command, length (2 bytes), payload (length bytes), CRC (2 bytes)
 * Numbers are little-endian; the CRC is CRC-16/CCITT-FALSE (init 0xFFFF) over command, length and
 * payload. An answer has the command with bit 7 set, and its payload starts with a status byte.
 *
 *   0x01 hello          -> "FANA", wrapper version, engine clock Hz, firmware version (4 bytes each),
 *                          capture samples (2), largest payload (2), profile (1: 0, the full machine),
 *                          board (1: FANAHCOM_BOARD, 0 Arty Z7-20, 1 PYNQ-Z2; since firmware 2.2)
 *   0x02 write          n x (engine address 2, data 8)
 *   0x03 read           n x (engine address 2)            -> n x data 8
 *   0x04 read block     address 2, count 2                -> count x low word 4 (address, address + 1, ...)
 *   0x05 reset engine
 *   0x06 write block    address 2, then n x data 4        (address, address + 1, ...; high words 0)
 *   0x07 read ranges    n x (address 2, count 2)          -> the low words of every range, one after the other
 *   0x08 stream         most samples 2 (0: all that fit)  -> lost in the FIFO 2, lost in the ring 2, count 2,
 *                                                            count x sample 8 (A, B, C, D: 16 bits each)
 *   0x09 stream start   decimation 4 (0: off)             empties the FIFO and the ring
 *   0x0A startup patch  1 begin: length 4 | 2 data: offset 4, bytes | 3 commit: CRC-32 4 (erase, program,
 *                       verify) | 4 clear (its name table too) | 5 info -> stored 1, length 4, CRC-32 4 | 6 run it now
 *   0x0B names          FANAHCOM (design 3.6): 0 load: table (into the Forth cores' NAMES) | 1 store: table
 *                       (flash, beside the startup patch) | 2 clear the stored one
 *
 * The startup patch in the QSPI flash at FLASH_PATCH: a header ("FPAT", version 1, length, CRC-32 of
 * the records) and the engine writes as records of command 0x02 (address 2, data 8), run at power-up.
 * Engine addresses and data: AnalogComputer.Engine.HardwareImage; the wrapper (fanacom_top.v) maps
 * engine address a to byte address 8a: low word at +0, high word at +4 (writing the high word sends both).
 */
#include <stdint.h>
#include <string.h>
#include "xparameters.h"
#include "xil_io.h"
#include "xtime_l.h"
#include "flash.h"
#include "link.h"
#include "analog.h"

#define SOF              LINK_SOF
#define MAX_PAYLOAD      LINK_MAX_PAYLOAD
#define CAPTURE_SAMPLES  4096u
#define ENGINE           0x43C00000u
#define WRAPPER          (ENGINE + 0x80000u)
#define STREAM           (ENGINE + 8 * 0xF030u)  /* status; the sample at + 8 (low word takes it out) */
#define RING             (1u << 20)               /* samples in DDR: 26 s at 40 kS/s */
#define PATCH_ADDR       FLASH_PATCH
#define PATCH_MAX        0x100000u                /* header and records */
#define PATCH_MAGIC      0x54415046u              /* "FPAT" */
#define NAMES_MAGIC      0x534D414Eu              /* "NAMS": the table's first cell */
#define FNAM_MAGIC       0x4D414E46u              /* "FNAM": the stored table's header */

enum { OK = 0, BAD_CRC = 1, UNKNOWN = 2, BAD_LENGTH = 3, BAD_ADDRESS = 4, FLASH_FAILED = 5 };

static uint8_t tx[MAX_PAYLOAD + 8];

/* the stream */
static uint64_t ring[RING];
static uint32_t ring_in, ring_out, ring_lost, fifo_lost;
static int streaming;

/* the startup patch: header (16 bytes) and records, as staged and as stored */
static uint8_t patch[PATCH_MAX];
static uint32_t patch_len;

/* the name table: the IDE's last (live), and the stored one read at power-up (header 16 bytes first) */
static uint8_t names_live[NAMES_MAX], names_stored[16 + NAMES_MAX];
static uint32_t names_live_len, names_stored_len;

/* takes the samples out of the wrapper's FIFO into the ring (whenever the program waits) */
void analog_drain(void)
{
    if (!streaming)
        return;
    uint32_t s = Xil_In32(STREAM);
    uint32_t n = s & 0x1FFF;
    if (n > 64)                                    /* a few at a time: a command's bytes keep coming */
        n = 64;
    fifo_lost = s >> 16;
    while (n--) {
        uint32_t lo = Xil_In32(STREAM + 8), hi = Xil_In32(STREAM + 12);
        if (ring_in - ring_out < RING)
            ring[ring_in++ & (RING - 1)] = (uint64_t)hi << 32 | lo;
        else if (ring_lost != 0xFFFF)
            ring_lost++;
    }
}

static uint32_t crc32(const uint8_t *p, uint32_t n)
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++)
            c = (c & 1) ? (c >> 1) ^ 0xEDB88320u : c >> 1;
    }
    return ~c;
}

static uint16_t get16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t get32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { for (int k = 0; k < 4; k++) p[k] = (uint8_t)(v >> 8 * k); }

static void engine_write(uint32_t a, uint32_t lo, uint32_t hi)
{
    Xil_Out32(ENGINE + 8 * a, lo);
    Xil_Out32(ENGINE + 8 * a + 4, hi);
}

static void send(uint8_t cmd, uint32_t n)      /* the payload is in tx + 4, n bytes */
{
    tx[0] = SOF;
    tx[1] = cmd | 0x80;
    put16(tx + 2, (uint16_t)n);
    put16(tx + 4 + n, link_crc16(tx + 1, n + 3));
    port_message(tx, n + 6);
}

static void answer(uint8_t cmd, uint8_t status)
{
    tx[4] = status;
    send(cmd, 1);
}

/* the stored patch's engine writes, after an engine reset; 1 when there was one */
static int run_patch(void)
{
    uint8_t h[16];
    if (!flash_read(PATCH_ADDR, h, 16) || get32(h) != PATCH_MAGIC || get32(h + 4) != 1)
        return 0;
    uint32_t len = get32(h + 8);
    if (len % 10 || len > PATCH_MAX - 16 || !flash_read(PATCH_ADDR + 16, patch + 16, len)
        || crc32(patch + 16, len) != get32(h + 12))
        return 0;
    Xil_Out32(WRAPPER + 12, 1);
    for (uint32_t k = 0; k < len; k += 10)
        engine_write(get16(patch + 16 + k), get32(patch + 18 + k), get32(patch + 22 + k));
    return 1;
}

/* a name table: "NAMS", entries, frame time, load count, then 32 bytes per entry */
static int names_valid(const uint8_t *t, uint32_t n)
{
    return n >= 16 && n <= NAMES_MAX && get32(t) == NAMES_MAGIC && get32(t + 4) <= (NAMES_MAX - 16) / 32
        && 16 + 32 * get32(t + 4) == n;
}

static void names_message(const uint8_t *p, uint32_t n)
{
    if (n < 1) { answer(0x0B, BAD_LENGTH); return; }
    switch (p[0]) {
    case 0:                                        /* load into the cores */
        if (!names_valid(p + 1, n - 1)) { answer(0x0B, BAD_LENGTH); return; }
        memcpy(names_live, p + 1, n - 1);
        names_live_len = n - 1;
        names_load(names_live, names_live_len);
        answer(0x0B, OK);
        return;
    case 1: {                                      /* store beside the startup patch */
        if (!names_valid(p + 1, n - 1)) { answer(0x0B, BAD_LENGTH); return; }
        uint32_t len = n - 1, total = 16 + len;
        put32(names_stored, FNAM_MAGIC);
        put32(names_stored + 4, len);
        put32(names_stored + 8, crc32(p + 1, len));
        put32(names_stored + 12, 0);
        memcpy(names_stored + 16, p + 1, len);
        names_stored_len = 0;
        if (!flash_erase(FLASH_NAMES, total) || !flash_program(FLASH_NAMES, names_stored, total)) {
            answer(0x0B, FLASH_FAILED);
            return;
        }
        for (uint32_t at = 0; at < total; at += 256) {
            uint8_t back[256];
            uint32_t k = total - at < 256 ? total - at : 256;
            if (!flash_read(FLASH_NAMES + at, back, k) || memcmp(back, names_stored + at, k)) {
                answer(0x0B, FLASH_FAILED);
                return;
            }
        }
        names_stored_len = len;
        answer(0x0B, OK);
        return;
    }
    case 2:                                        /* clear the stored one */
        names_stored_len = 0;
        answer(0x0B, flash_erase(FLASH_NAMES, 16) ? OK : FLASH_FAILED);
        return;
    default:
        answer(0x0B, UNKNOWN);
        return;
    }
}

/* the stored table, when the flash holds one and a startup patch with it */
static void names_read_stored(void)
{
    uint8_t h[16];
    names_stored_len = 0;
    if (!flash_read(PATCH_ADDR, h, 16) || get32(h) != PATCH_MAGIC)
        return;
    if (!flash_read(FLASH_NAMES, h, 16) || get32(h) != FNAM_MAGIC || get32(h + 4) > NAMES_MAX)
        return;
    uint32_t len = get32(h + 4);
    if (!flash_read(FLASH_NAMES + 16, names_stored + 16, len) || crc32(names_stored + 16, len) != get32(h + 8)
        || !names_valid(names_stored + 16, len))
        return;
    names_stored_len = len;
}

const uint8_t *analog_names(uint32_t *n)
{
    if (names_live_len) {
        *n = names_live_len;
        return names_live;
    }
    if (names_stored_len) {
        *n = names_stored_len;
        return names_stored + 16;
    }
    return 0;
}

static void startup_patch(const uint8_t *p, uint32_t n)
{
    uint8_t *o = tx + 5;
    if (n < 1) { answer(0x0A, BAD_LENGTH); return; }
    switch (p[0]) {
    case 1:                                        /* begin: the records' length */
        if (n != 5 || get32(p + 1) % 10 || get32(p + 1) > PATCH_MAX - 16) { answer(0x0A, BAD_LENGTH); return; }
        patch_len = get32(p + 1);
        answer(0x0A, OK);
        return;
    case 2: {                                      /* data at an offset into the records */
        if (n < 5) { answer(0x0A, BAD_LENGTH); return; }
        uint32_t at = get32(p + 1), k = n - 5;
        if (at + k > patch_len) { answer(0x0A, BAD_ADDRESS); return; }
        for (uint32_t i = 0; i < k; i++)
            patch[16 + at + i] = p[5 + i];
        answer(0x0A, OK);
        return;
    }
    case 3: {                                      /* commit: erase, program, read back */
        if (n != 5) { answer(0x0A, BAD_LENGTH); return; }
        uint32_t crc = crc32(patch + 16, patch_len);
        if (crc != get32(p + 1)) { answer(0x0A, BAD_CRC); return; }
        put32(patch, PATCH_MAGIC);
        put32(patch + 4, 1);
        put32(patch + 8, patch_len);
        put32(patch + 12, crc);
        uint32_t total = 16 + patch_len;
        if (!flash_erase(PATCH_ADDR, total) || !flash_program(PATCH_ADDR, patch, total)) { answer(0x0A, FLASH_FAILED); return; }
        for (uint32_t at = 0; at < total; at += 256) {
            uint8_t back[256];
            uint32_t k = total - at < 256 ? total - at : 256;
            if (!flash_read(PATCH_ADDR + at, back, k)) { answer(0x0A, FLASH_FAILED); return; }
            for (uint32_t i = 0; i < k; i++)
                if (back[i] != patch[at + i]) { answer(0x0A, FLASH_FAILED); return; }
        }
        answer(0x0A, OK);
        return;
    }
    case 4:                                        /* clear: the header's sector, and the names */
        answer(0x0A, flash_erase(PATCH_ADDR, 16) && flash_erase(FLASH_NAMES, 16) ? OK : FLASH_FAILED);
        names_stored_len = 0;
        return;
    case 5: {                                      /* info */
        uint8_t h[16];
        if (!flash_read(PATCH_ADDR, h, 16)) { answer(0x0A, FLASH_FAILED); return; }
        int stored = get32(h) == PATCH_MAGIC && get32(h + 4) == 1 && get32(h + 8) <= PATCH_MAX - 16;
        o[0] = (uint8_t)stored;
        put32(o + 1, stored ? get32(h + 8) : 0);
        put32(o + 5, stored ? get32(h + 12) : 0);
        tx[4] = OK;
        send(0x0A, 10);
        return;
    }
    case 6:                                        /* run the stored patch now, as at power-up */
        answer(0x0A, run_patch() ? OK : FLASH_FAILED);
        return;
    default:
        answer(0x0A, UNKNOWN);
        return;
    }
}

void analog_message(uint8_t cmd, const uint8_t *p, uint32_t n)
{
    uint8_t *o = tx + 5;
    switch (cmd) {
    case 0x01:
        put32(o, Xil_In32(WRAPPER));
        put32(o + 4, Xil_In32(WRAPPER + 4));
        put32(o + 8, Xil_In32(WRAPPER + 8));
        put32(o + 12, ANALOG_FIRMWARE);
        put16(o + 16, CAPTURE_SAMPLES);
        put16(o + 18, MAX_PAYLOAD);
        o[20] = 0;
        o[21] = FANAHCOM_BOARD;
        tx[4] = OK;
        send(cmd, 23);
        return;
    case 0x02:
        if (n % 10) { answer(cmd, BAD_LENGTH); return; }
        for (uint32_t k = 0; k < n; k += 10)
            engine_write(get16(p + k), get32(p + k + 2), get32(p + k + 6));
        answer(cmd, OK);
        return;
    case 0x03:
        if (n % 2 || n / 2 * 8 + 1 > MAX_PAYLOAD) { answer(cmd, BAD_LENGTH); return; }
        for (uint32_t k = 0; k < n / 2; k++) {
            uint32_t a = get16(p + 2 * k);
            put32(o + 8 * k, Xil_In32(ENGINE + 8 * a));          /* the low word first: it reads the engine */
            put32(o + 8 * k + 4, Xil_In32(ENGINE + 8 * a + 4));
        }
        tx[4] = OK;
        send(cmd, n / 2 * 8 + 1);
        return;
    case 0x04: {
        if (n != 4) { answer(cmd, BAD_LENGTH); return; }
        uint32_t a = get16(p), count = get16(p + 2);
        if (count * 4 + 1 > MAX_PAYLOAD) { answer(cmd, BAD_LENGTH); return; }
        if (a + count > 0x10000) { answer(cmd, BAD_ADDRESS); return; }
        for (uint32_t k = 0; k < count; k++)
            put32(o + 4 * k, Xil_In32(ENGINE + 8 * (a + k)));
        tx[4] = OK;
        send(cmd, count * 4 + 1);
        return;
    }
    case 0x05:
        Xil_Out32(WRAPPER + 12, 1);
        streaming = 0;                             /* the reset turned the stream off */
        ring_in = ring_out = ring_lost = fifo_lost = 0;
        answer(cmd, OK);
        return;
    case 0x06: {
        if (n < 2 || (n - 2) % 4) { answer(cmd, BAD_LENGTH); return; }
        uint32_t a = get16(p), count = (n - 2) / 4;
        if (a + count > 0x10000) { answer(cmd, BAD_ADDRESS); return; }
        for (uint32_t k = 0; k < count; k++)
            engine_write(a + k, get32(p + 2 + 4 * k), 0);
        answer(cmd, OK);
        return;
    }
    case 0x07: {
        if (n % 4) { answer(cmd, BAD_LENGTH); return; }
        uint32_t total = 0;
        for (uint32_t k = 0; k < n; k += 4) {
            uint32_t a = get16(p + k), count = get16(p + k + 2);
            if (a + count > 0x10000) { answer(cmd, BAD_ADDRESS); return; }
            total += count;
        }
        if (total * 4 + 1 > MAX_PAYLOAD) { answer(cmd, BAD_LENGTH); return; }
        for (uint32_t k = 0; k < n; k += 4) {
            uint32_t a = get16(p + k), count = get16(p + k + 2);
            for (uint32_t i = 0; i < count; i++, o += 4)
                put32(o, Xil_In32(ENGINE + 8 * (a + i)));
        }
        tx[4] = OK;
        send(cmd, total * 4 + 1);
        return;
    }
    case 0x08: {
        if (n != 2) { answer(cmd, BAD_LENGTH); return; }
        analog_drain();
        uint32_t most = get16(p), fit = (MAX_PAYLOAD - 7) / 8, have = ring_in - ring_out;
        if (most == 0 || most > fit)
            most = fit;
        uint32_t k = have < most ? have : most;
        put16(o, (uint16_t)(fifo_lost > 0xFFFF ? 0xFFFF : fifo_lost));
        put16(o + 2, (uint16_t)ring_lost);
        put16(o + 4, (uint16_t)k);
        for (uint32_t i = 0; i < k; i++) {
            uint64_t s = ring[ring_out++ & (RING - 1)];
            put32(o + 6 + 8 * i, (uint32_t)s);
            put32(o + 10 + 8 * i, (uint32_t)(s >> 32));
        }
        tx[4] = OK;
        send(cmd, 7 + 8 * k);
        return;
    }
    case 0x09:
        if (n != 4) { answer(cmd, BAD_LENGTH); return; }
        engine_write(0xF030, get32(p), 0);
        ring_in = ring_out = ring_lost = fifo_lost = 0;
        streaming = get32(p) != 0;
        answer(cmd, OK);
        return;
    case 0x0A:
        startup_patch(p, n);
        return;
    case 0x0B:
        names_message(p, n);
        return;
    default:
        answer(cmd, UNKNOWN);
        return;
    }
}

void analog_refuse(uint8_t cmd, uint8_t status)
{
    answer(cmd, status);
}

void analog_init(void)
{
    run_patch();                                   /* a stored patch starts computing at once */
    names_read_stored();                           /* and its names wait for the Forth cores */
}

/* the owner register (engine address 0xF060): its low word; the Forth window shows the Pmod pins it takes */
uint32_t analog_owner(void)
{
    return Xil_In32(ENGINE + 8 * 0xF060u) & 0xFFFF;
}
