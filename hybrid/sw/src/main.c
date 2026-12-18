/*
 * FANAHCOM - the ARM program (bare metal, Cortex-A9 core 0), design 3.5: both machines on the one USB
 * serial port, 4,000,000 baud 8N1.
 *
 * The analog machine: FANACOM's messages (0xA5 ...) go to analog.c, which carries them to the engine's
 * registers and answers each one; it keeps the stream and the startup patch. link.c takes them out of
 * the incoming bytes; everything else is the Forth terminal.
 *
 * The Forth cores, as ZYNQ-DualCore-FORTH32's firmware: it loads the Forth kernel image into the RAM of
 * each HF32 core over AXI-Lite, verifies it and releases the core. The port then carries Forth's
 * terminal as plain bytes. Service requests start with SOH (0x01) and end with LF; the answer starts
 * with SOH as well and is never mixed into Forth's output. A 0x01 or 0xA5 that Forth itself prints goes
 * out doubled; FANACOM's answers go out whole between two pieces of Forth output. Ctrl-R (0x12) typed
 * at a terminal restarts the core the input points at. Protocol 3, two cores: each has its own input
 * ring, output ring, saved source and start count. The terminal input goes to one of them (request
 * "input n", core 0 after power-up). Core 0's output goes to the port; core 1's waits in its ring until
 * a client asks for both with "mux on": then the output of both goes out, each run behind a core marker
 * (SOH "@n" LF). Requests about one Forth take a trailing core number (status 1, restart skip 1, ...).
 *
 * The input rings (64 KB each, a whole source fits) feed the RX FIFOs as Forth reads them. Forth's
 * output waits in the TX FIFO when the port is busy, so nothing that goes to the port is ever dropped.
 * Received bytes go into a ring under the UART's interrupt.
 *
 * One Forth source per core is saved in the QSPI flash (FLASH_SOURCE0, FLASH_SOURCE1). At power-up,
 * after the startup patch, and at every restart it is fed to that core after the kernel (autostart),
 * unless autostart is off, BTN3 is held, or the restart asks to skip it.
 *
 * The dictionary and the stacks are read while the core is paused (CTRL bit 1); the stacks are the
 * copies the kernel's QUIT makes before each line.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "xil_io.h"
#include "xparameters.h"
#include "xtime_l.h"
#include "xuartps.h"
#include "xscugic.h"
#include "xil_exception.h"
#include "flash.h"
#include "forth_image.h"
#include "link.h"
#include "analog.h"

#define FIRMWARE_NAME       "fanahcom"
#define VERSION_TEXT_(a, b) #a "." #b
#define VERSION_TEXT(a, b)  VERSION_TEXT_(a, b)
#define FIRMWARE_VERSION    VERSION_TEXT(ANALOG_FIRMWARE_MAJOR, ANALOG_FIRMWARE_MINOR)
#define PROTOCOL_VERSION    3               /* 3: two cores; 2: 32-bit cells and the float stack */
#define MAX_CORES           2

#define UART                XPAR_PS7_UART_0_BASEADDR
#define BAUD                4000000u
#define RX_SIZE             65536u          /* the received bytes, a power of two */

#define FORTH_BASE          0x43D00000u     /* hybrid/build_hw.tcl; FANACOM at 0x43C00000 */
#define CORE1_OFFSET        0x40            /* core 1's registers 0x00..0x14 */
#define REG_CTRL            0x00            /* per core */
#define REG_MEM_ADDR        0x04            /* per core */
#define REG_MEM_DATA        0x08            /* per core */
#define REG_TX_POP          0x0C            /* per core */
#define REG_RX_PUSH         0x10            /* per core */
#define REG_STATUS          0x14            /* per core */
#define REG_BOARD           0x18
#define REG_PORT0           0x1C            /* three ports, 4 bytes apart */
#define REG_PWM             0x28
#define REG_XADC            0x2C
#define REG_PG_STATUS       0x30            /* pattern generator: step, status */
#define REG_PG_OUT          0x34            /* its enable mask and current levels */
#define REG_FUNC            0x38            /* pin functions: write selects, read gives one */
#define REG_CORES           0x3C            /* number of cores, words in each mailbox */
#define FUNC_COUNT          14              /* UART, SPI, I2C, DDS signals and the tone */

#define CTRL_HOLD           0x1
#define CTRL_PAUSE          0x2
#define STATUS_RX_FULL      0x1
#define STATUS_BTN3         0x80            /* debounced, STATUS bits 7..4 = BTN3..BTN0 */
#define TX_VALID            0x100

#define SOH                 0x01
#define CTRL_R              0x12            /* restart from a terminal program */
#define LINE_MAX            128
#define REQUEST_TIMEOUT     (COUNTS_PER_SECOND * 2)     /* between two bytes of a request */
#define LINK_PAUSE          (COUNTS_PER_SECOND / 20)    /* ends a FANACOM message (link.h) */

#define IN_SIZE             65536u          /* powers of two */
#define OUT_SIZE            4096u

#define SOURCE_MAGIC        0x32334648u     /* "HF32" */
#define SOURCE_HEADER       16u
#define SOURCE_MAX          (FLASH_SECTOR - SOURCE_HEADER)

#define STACK_MAX           20              /* ssnap and fssnap in kernel.fs */
#define PC_MASK             0x7FFF          /* STATUS bits 30..16: the CPU's word address */
#define DICT_MAX            2048
#define NAME_MAX            31

/* one Forth core and what the ARM keeps for it */
struct core {
    int index;
    u32 base;                                       /* its registers 0x00..0x14 */
    u32 flash_base;                                 /* its saved source's sector */
    u8 *in_ring, *out_ring;
    u32 in_head, in_tail, out_head, out_tail;       /* free-running indices */
    u32 out_dropped;                                /* oldest bytes dropped (not sent) */
    u16 starts;
    int running;
    struct {
        u32 magic, length, crc, autostart;
    } stored;                                       /* the saved source's header as stored */
    int stored_state;                               /* 0 none, 1 stored, 2 damaged */
    u8 *sector;                                     /* the image of the whole sector */
    u32 feed_pos, feed_len;                         /* autostart feed out of sector[] */
    const char *last_start;                         /* "none", "fed" or "skipped" */
};

/* the output rings hold Forth's bytes as printed; a SOH is doubled on its way to the UART */
static u8 in_ring0[IN_SIZE], in_ring1[IN_SIZE], out_ring0[OUT_SIZE], out_ring1[OUT_SIZE];
static u8 sector0[FLASH_SECTOR], sector1[FLASH_SECTOR], staging[SOURCE_MAX];
static struct core cores[MAX_CORES] = {
    { 0, FORTH_BASE, FLASH_SOURCE0, in_ring0, out_ring0 },
    { 1, FORTH_BASE + CORE1_OFFSET, FLASH_SOURCE1, in_ring1, out_ring1 },
};
static struct core *const c0 = &cores[0];          /* core 0: requests without a core */
static int ncores = 1;                              /* 2 on the dual-core logic */
static int input_core;                              /* where terminal input goes */
static int mux;                                     /* both cores' output on the UART */
static int out_core;                                /* whose output the UART carries now;
                                                       -1: not yet marked since mux on */
static u8 marker[4];                                /* a core marker on its way out */
static int marker_left;
static int soh_half;                                /* the first of a doubled SOH or 0xA5 is out */
static u16 image_checksum;                          /* 16-bit sum of the image's words */

/* the request being received: its line, then the payload of a store */
static enum { TERMINAL, LINE, PAYLOAD } rx_mode;
static char line[LINE_MAX + 1];
static u32 line_len, payload_len, payload_pos, payload_crc;
static int payload_auto;
static struct core *payload_core;
static XTime rx_last;

static XUartPs uart;
static XScuGic gic;
static u8 rx_ring[RX_SIZE];                         /* filled by the UART's interrupt */
static volatile u32 rx_head;
static u32 rx_tail, rx_lost;

/* ------------------------------------------------------------------------------------ */
/* UART and Forth's FIFOs                                                               */
/* ------------------------------------------------------------------------------------ */

/* into a core's output ring; full, it drops the oldest byte */
static void out_put(struct core *c, u8 b)
{
    if (c->out_head - c->out_tail == OUT_SIZE) {
        c->out_tail++;
        c->out_dropped++;
        if (c->index == out_core)
            soh_half = 0;
    }
    c->out_ring[c->out_head++ % OUT_SIZE] = b;
}

static void out_put_str(struct core *c, const char *s)
{
    while (*s)
        out_put(c, (u8)*s++);
}

/* whether a core's output goes to the UART now (core 0 always, core 1 with mux on) */
static int to_uart(const struct core *c)
{
    return c->index == 0 || mux;
}

static int has_output(const struct core *c)
{
    return c->out_head != c->out_tail;
}

/* another core whose output may go out, or -1 */
static int other_output(void)
{
    for (int k = 0; k < ncores; k++)
        if (k != out_core && to_uart(&cores[k]) && has_output(&cores[k]))
            return k;
    return -1;
}

/* the output rings into the UART, a SOH or 0xA5 doubled; with mux on a core marker goes out
   before a run of another core's output, which starts when the current core's ring is
   empty or at the end of one of its lines. SEND_ALL waits for room in the UART until the rings
   are empty, SEND_SETTLE only until no marker or doubled byte is half out (a FANACOM answer
   may follow then). */
enum { SEND_SOME, SEND_ALL, SEND_SETTLE };

static void uart_send(int mode)
{
    for (;;) {
        if (mode == SEND_SETTLE && !marker_left && !soh_half)
            return;
        if (XUartPs_IsTransmitFull(UART)) {
            if (mode == SEND_SOME)
                return;
            analog_drain();
            continue;
        }
        if (marker_left) {
            XUartPs_WriteReg(UART, XUARTPS_FIFO_OFFSET, marker[4 - marker_left]);
            marker_left--;
            continue;
        }
        struct core *c = out_core >= 0 ? &cores[out_core] : 0;
        if (!c || !has_output(c) || !to_uart(c)) {
            int k = other_output();
            if (k < 0)
                return;
            out_core = k;
            if (mux) {
                marker[0] = SOH; marker[1] = '@'; marker[2] = '0' + k; marker[3] = '\n';
                marker_left = 4;
            }
            continue;
        }
        u8 b = c->out_ring[c->out_tail % OUT_SIZE];
        XUartPs_WriteReg(UART, XUARTPS_FIFO_OFFSET, b);
        if ((b == SOH || b == LINK_SOF) && !soh_half) {
            soh_half = 1;
            continue;
        }
        soh_half = 0;
        c->out_tail++;
        if (b == '\n' && mux) {                     /* a line ended: the other core's turn */
            int k = other_output();
            if (k >= 0) {
                out_core = k;
                marker[0] = SOH; marker[1] = '@'; marker[2] = '0' + k; marker[3] = '\n';
                marker_left = 4;
            }
        }
    }
}

/* Forth's output into the output rings and, on the terminal, the rings into the UART
   (there a core whose output goes to the UART waits while its ring is full); the autostart
   feed and the input rings into the RX FIFOs */
static void pump(void)
{
    for (int k = 0; k < ncores; k++) {
        struct core *c = &cores[k];

        for (int i = 0; i < 64; i++) {
            if (to_uart(c) && c->out_head - c->out_tail == OUT_SIZE)
                break;
            u32 t = Xil_In32(c->base + REG_TX_POP);
            if (!(t & TX_VALID))
                break;
            out_put(c, (u8)t);
        }
        while (c->feed_pos < c->feed_len && c->in_head - c->in_tail < IN_SIZE)
            c->in_ring[c->in_head++ % IN_SIZE] = c->sector[SOURCE_HEADER + c->feed_pos++];
        while (c->in_tail != c->in_head && !(Xil_In32(c->base + REG_STATUS) & STATUS_RX_FULL))
            Xil_Out32(c->base + REG_RX_PUSH, c->in_ring[c->in_tail++ % IN_SIZE]);
    }
    uart_send(SEND_SOME);
}

/* sends what Forth printed so far, then blocks on the UART */
static void send_flush(void)
{
    uart_send(SEND_ALL);
}

/* one byte into the UART; while it is full the stream is emptied */
static void port_put(u8 b)
{
    while (XUartPs_IsTransmitFull(UART))
        analog_drain();
    XUartPs_WriteReg(UART, XUARTPS_FIFO_OFFSET, b);
}

static void send_bytes(const void *data, u32 length)
{
    const u8 *b = data;

    while (length--)
        port_put(*b++);
}

/* a FANACOM answer (analog.c): whole, after Forth's half-sent pieces */
void port_message(const uint8_t *m, uint32_t n)
{
    uart_send(SEND_SETTLE);
    send_bytes(m, n);
}

/* ------------------------------------------------------------------------------------ */
/* Saved source                                                                         */
/* ------------------------------------------------------------------------------------ */

static u32 crc32(const u8 *data, u32 length)
{
    u32 crc = 0xFFFFFFFFu;

    while (length--) {
        crc ^= *data++;
        for (int k = 0; k < 8; k++)
            crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1));
    }
    return ~crc;
}

/* reads the core's sector and checks the header and CRC */
static void source_load(struct core *c)
{
    c->stored_state = 0;
    if (!flash_read(c->flash_base, c->sector, FLASH_SECTOR))
        return;
    memcpy(&c->stored, c->sector, sizeof c->stored);
    if (c->stored.magic != SOURCE_MAGIC)
        return;
    c->stored_state = c->stored.length <= SOURCE_MAX &&
                      crc32(c->sector + SOURCE_HEADER, c->stored.length) == c->stored.crc ? 1 : 2;
}

/* writes header + source from the core's sector[] and checks the flash against it */
static int source_write(struct core *c, u32 length)
{
    static u8 check[FLASH_SECTOR];

    if (!flash_erase(c->flash_base, FLASH_SECTOR) ||
        !flash_program(c->flash_base, c->sector, SOURCE_HEADER + length) ||
        !flash_read(c->flash_base, check, SOURCE_HEADER + length) ||
        memcmp(check, c->sector, SOURCE_HEADER + length)) {
        source_load(c);
        return 0;
    }
    source_load(c);
    return c->stored_state == 1;
}

/* the source in staging[] becomes the core's saved source */
static int source_commit(struct core *c, u32 length, u32 crc, int autostart)
{
    c->stored.magic = SOURCE_MAGIC;
    c->stored.length = length;
    c->stored.crc = crc;
    c->stored.autostart = autostart;
    memcpy(c->sector, &c->stored, sizeof c->stored);
    memcpy(c->sector + SOURCE_HEADER, staging, length);
    return source_write(c, length);
}

/* ------------------------------------------------------------------------------------ */
/* Forth                                                                                */
/* ------------------------------------------------------------------------------------ */

static void names_write(struct core *c, const uint8_t *t, uint32_t n);

static int load_and_start(struct core *c, int skip_autostart)
{
    char text[112];
    int i, errors = 0;

    Xil_Out32(c->base + REG_CTRL, CTRL_HOLD);       /* hold the core in reset, FIFOs cleared */
    c->running = 0;
    c->in_tail = c->in_head;
    c->feed_pos = c->feed_len = 0;
    c->last_start = "none";
    Xil_Out32(c->base + REG_MEM_ADDR, 0);
    for (i = 0; i < FORTH_IMAGE_WORDS; i++)
        Xil_Out32(c->base + REG_MEM_DATA, forth_image[i]);

    for (i = 0; i < FORTH_IMAGE_WORDS; i++) {
        Xil_Out32(c->base + REG_MEM_ADDR, i);
        if (Xil_In32(c->base + REG_MEM_DATA) != forth_image[i])
            errors++;
    }

    c->starts++;
    if (errors) {
        snprintf(text, sizeof text, "\r\n[%s] core %d: kernel image VERIFY FAILED (%d words), "
                 "core stays in reset\r\n", FIRMWARE_NAME, c->index, errors);
        out_put_str(c, text);
        return 0;
    }
    snprintf(text, sizeof text, "\r\n[%s] %s, core %d, kernel %d words loaded and verified\r\n",
             FIRMWARE_NAME, FIRMWARE_VERSION, c->index, FORTH_IMAGE_WORDS);
    out_put_str(c, text);

    if (c->stored_state == 1 && c->stored.autostart) {
        if (skip_autostart || (Xil_In32(FORTH_BASE + REG_STATUS) & STATUS_BTN3)) {
            c->last_start = "skipped";
            snprintf(text, sizeof text, "[%s] autostart skipped\r\n", FIRMWARE_NAME);
            out_put_str(c, text);
        } else {
            c->last_start = "fed";
            c->feed_len = c->stored.length;
            snprintf(text, sizeof text, "[%s] autostart: %lu bytes of saved source\r\n",
                     FIRMWARE_NAME, (unsigned long)c->stored.length);
            out_put_str(c, text);
        }
    }
    {                                               /* FANAHCOM: the patch's names, before it runs */
        uint32_t n;
        const uint8_t *t = analog_names(&n);
        if (t)
            names_write(c, t, n);
    }
    Xil_Out32(c->base + REG_CTRL, 0);               /* run */
    c->running = 1;
    return 1;
}

static u32 ram_read(struct core *c, u32 byte_address)
{
    Xil_Out32(c->base + REG_MEM_ADDR, (byte_address >> 2) & 0x7FFF);
    return Xil_In32(c->base + REG_MEM_DATA);
}

static u8 ram_byte(struct core *c, u32 byte_address)
{
    return ram_read(c, byte_address) >> (8 * (byte_address & 3));
}

static void cpu_pause(struct core *c)
{
    Xil_Out32(c->base + REG_CTRL, c->running ? CTRL_PAUSE : CTRL_HOLD);
}

static void cpu_resume(struct core *c)
{
    Xil_Out32(c->base + REG_CTRL, c->running ? 0 : CTRL_HOLD);
}

/* FANAHCOM (design 3.6): a name table into the core's NAMES, word by word (the address counts up) */
static void names_write(struct core *c, const uint8_t *t, uint32_t n)
{
    Xil_Out32(c->base + REG_MEM_ADDR, (FORTH_NAMES_ADDR >> 2) & 0x7FFF);
    for (uint32_t i = 0; i + 4 <= n; i += 4)
        Xil_Out32(c->base + REG_MEM_DATA, t[i] | t[i + 1] << 8 | t[i + 2] << 16 | (u32)t[i + 3] << 24);
}

/* the IDE's new table: each running core paused meanwhile, so a program never sees half of one */
void names_load(const uint8_t *t, uint32_t n)
{
    for (int k = 0; k < ncores; k++) {
        struct core *c = &cores[k];
        if (!c->running)
            continue;                              /* load_and_start gives it the table */
        cpu_pause(c);
        names_write(c, t, n);
        cpu_resume(c);
    }
}

/* words waiting in the core's mailbox from the other core */
static u32 mailbox_count(const struct core *c)
{
    if (ncores < 2)
        return 0;
    return (Xil_In32(FORTH_BASE + REG_CORES) >> (c->index ? 16 : 8)) & 0x3F;
}

/* reads the stacks QUIT copied at the last prompt; SDEPTH is -1 while the copies are made,
   so a pause in the middle lets the core run 10 us and reads again. The float stack's depth
   goes to *fdepth and its items (bits) to fitems, when fitems is given. */
static int stack_snapshot(struct core *c, u32 *items, u32 *fitems, int *fdepth)
{
    XTime start, now;

    for (int attempt = 0; attempt < 100; attempt++) {
        u32 depth, fd = 0;

        cpu_pause(c);
        depth = ram_read(c, FORTH_SDEPTH_ADDR);
        if (depth <= STACK_MAX) {
            for (u32 i = 0; i < depth; i++)
                items[i] = ram_read(c, FORTH_SSNAP_ADDR + 4 * i);
            fd = ram_read(c, FORTH_FSDEPTH_ADDR);
            if (fd > STACK_MAX)
                fd = 0;
            if (fitems)
                for (u32 i = 0; i < fd; i++)
                    fitems[i] = ram_read(c, FORTH_FSSNAP_ADDR + 4 * i);
        }
        cpu_resume(c);
        if (depth <= STACK_MAX) {
            if (fdepth)
                *fdepth = fd;
            return depth;
        }
        XTime_GetTime(&start);
        do
            XTime_GetTime(&now);
        while (now - start < COUNTS_PER_SECOND / 100000);
    }
    return -1;
}

/* ------------------------------------------------------------------------------------ */
/* Service requests                                                                     */
/* ------------------------------------------------------------------------------------ */

static u8 reply[FLASH_SECTOR + 4096];         /* largest: the saved source */

static void answer(const char *name, const void *payload, u32 length)
{
    char head[64];

    send_flush();
    snprintf(head, sizeof head, "%cok %s %lu\n", SOH, name, (unsigned long)length);
    send_bytes(head, strlen(head));
    send_bytes(payload, length);
}

static void refuse(const char *name, const char *reason)
{
    char head[64];

    send_flush();
    snprintf(head, sizeof head, "%cerr %s %s\n", SOH, name, reason);
    send_bytes(head, strlen(head));
}

static void request_version(void)
{
    int n = snprintf((char *)reply, sizeof reply,
                     "firmware %s %s\nprotocol %d\nkernel %d %04X\ncell 32\nfloat 32\ncores %d\nboard %s\n",
                     FIRMWARE_NAME, FIRMWARE_VERSION, PROTOCOL_VERSION, FORTH_IMAGE_WORDS,
                     image_checksum, ncores, BOARD_NAME);
    answer("version", reply, n);
}

static void request_status(struct core *c)
{
    u32 pending = (c->in_head - c->in_tail) + (c->feed_len - c->feed_pos);
    int n = snprintf((char *)reply, sizeof reply,
                     "state %s\npc %04lX\ninput %lu\nstarts %u\nsource %s\nlength %lu\n"
                     "crc %08lX\nautostart %s\nlast %s\ncore %d\nmailbox %lu\n",
                     c->running ? "running" : "held",
                     (unsigned long)((Xil_In32(c->base + REG_STATUS) >> 16) & PC_MASK),
                     (unsigned long)pending, c->starts,
                     c->stored_state == 1 ? "stored" : c->stored_state == 2 ? "damaged" : "none",
                     (unsigned long)(c->stored_state == 1 ? c->stored.length : 0),
                     (unsigned long)(c->stored_state == 1 ? c->stored.crc : 0),
                     c->stored_state == 1 && c->stored.autostart ? "on" : "off", c->last_start,
                     c->index, (unsigned long)mailbox_count(c));
    answer("status", reply, n);
}

/* walks the header list while the core is paused; links must point downwards */
static void request_words(struct core *c)
{
    u32 n, h;

    cpu_pause(c);
    n = snprintf((char *)reply, sizeof reply, "here %05lX\n",
                 (unsigned long)ram_read(c, FORTH_DP_ADDR));
    for (h = ram_read(c, FORTH_LATEST_ADDR); h != 0 && n < sizeof reply - 64; ) {
        u8 count = ram_byte(c, h + 4);
        u8 length = count & 0x1F;
        u32 link = ram_read(c, h);
        char flags[4];
        int f = 0;

        if (count & 0x80) flags[f++] = 'i';         /* immediate */
        if (count & 0x40) flags[f++] = 'h';         /* hidden */
        if (count & 0x20) flags[f++] = 'n';         /* inline */
        if (!f) flags[f++] = '-';
        flags[f] = 0;
        n += snprintf((char *)reply + n, sizeof reply - n, "%05lX %s ",
                      (unsigned long)((h + 5 + length + 3) & ~3u), flags);
        for (int k = 0; k < length; k++)
            reply[n++] = ram_byte(c, h + 5 + k);
        reply[n++] = '\n';
        if (link >= h)
            break;
        h = link;
    }
    cpu_resume(c);
    answer("words", reply, n);
}

/* line 1: depth and cells, line 2: "f", the float stack's depth and its items' bits */
static void request_stack(struct core *c)
{
    u32 items[STACK_MAX], fitems[STACK_MAX];
    int fdepth, depth = stack_snapshot(c, items, fitems, &fdepth);
    u32 n;

    if (depth < 0) {
        refuse("stack", "busy");
        return;
    }
    n = snprintf((char *)reply, sizeof reply, "%d", depth);
    for (int i = 0; i < depth; i++)
        n += snprintf((char *)reply + n, sizeof reply - n, " %08lX", (unsigned long)items[i]);
    n += snprintf((char *)reply + n, sizeof reply - n, "\nf %d", fdepth);
    for (int i = 0; i < fdepth; i++)
        n += snprintf((char *)reply + n, sizeof reply - n, " %08lX", (unsigned long)fitems[i]);
    reply[n++] = '\n';
    answer("stack", reply, n);
}

/* one entry of the pin function table (rtl/forth_system.v): bit 15 on, bits 5..0 pin */
static u16 pin_function(int f)
{
    Xil_Out32(FORTH_BASE + REG_FUNC, f);
    return Xil_In32(FORTH_BASE + REG_FUNC) & 0xFFFF;
}

static void request_board(void)
{
    u32 n = snprintf((char *)reply, sizeof reply, "board %08lX\nports",
                     (unsigned long)Xil_In32(FORTH_BASE + REG_BOARD));

    for (int p = 0; p < 3; p++)
        n += snprintf((char *)reply + n, sizeof reply - n, " %08lX",
                      (unsigned long)Xil_In32(FORTH_BASE + REG_PORT0 + 4 * p));
    n += snprintf((char *)reply + n, sizeof reply - n, "\npwm %08lX\nxadc",
                  (unsigned long)Xil_In32(FORTH_BASE + REG_PWM));
    for (int r = 0; r < 32; r++) {
        Xil_Out32(FORTH_BASE + REG_XADC, r);
        n += snprintf((char *)reply + n, sizeof reply - n, " %04lX",
                      (unsigned long)(Xil_In32(FORTH_BASE + REG_XADC) & 0xFFFF));
    }
    n += snprintf((char *)reply + n, sizeof reply - n, "\npg %08lX %08lX %04lX",
                  (unsigned long)Xil_In32(FORTH_BASE + REG_PG_STATUS),
                  (unsigned long)Xil_In32(FORTH_BASE + REG_PG_OUT),
                  (unsigned long)analog_owner());     /* 2.3: who has JA and JB (the Pmod converters) */
    n += snprintf((char *)reply + n, sizeof reply - n, "\nfn");
    for (int f = 0; f < FUNC_COUNT; f++)
        n += snprintf((char *)reply + n, sizeof reply - n, " %04X", pin_function(f));
    reply[n++] = '\n';
    answer("board", reply, n);
}

static void request_source(struct core *c)
{
    if (c->stored_state != 1)
        refuse("source", c->stored_state == 2 ? "damaged" : "none");
    else
        answer("source", c->sector + SOURCE_HEADER, c->stored.length);
}

static void finish_store(void)
{
    if (crc32(staging, payload_len) != payload_crc) {
        refuse("store", "crc");
        return;
    }
    send_flush();                                   /* the flash takes up to ~3 s */
    if (source_commit(payload_core, payload_len, payload_crc, payload_auto))
        answer("store", 0, 0);
    else
        refuse("store", "flash");
}

/* splits the line into at most six words */
static int split(char *s, char *argv[6])
{
    int argc = 0;

    for (char *t = strtok(s, " \t"); t && argc < 6; t = strtok(0, " \t"))
        argv[argc++] = t;
    return argc;
}

static int digits(const char *s)
{
    if (!*s)
        return 0;
    for (; *s; s++)
        if (*s < '0' || *s > '9')
            return 0;
    return 1;
}

/* the core a per-core request names with its last word (and removes it), core 0 without
   one; 0 when that core does not exist */
static struct core *core_arg(int *argc, char *argv[])
{
    int k = 0;

    if (*argc >= 2 && digits(argv[*argc - 1])) {
        k = atoi(argv[*argc - 1]);
        (*argc)--;
    }
    return k < ncores ? &cores[k] : 0;
}

static int per_core(const char *name)
{
    static const char *const names[] = {
        "status", "restart", "words", "stack", "source", "store", "erase", "autostart", 0
    };
    for (int i = 0; names[i]; i++)
        if (!strcmp(name, names[i]))
            return 1;
    return 0;
}

static void request(char *text)
{
    char *argv[6];
    int argc = split(text, argv);
    struct core *c = c0;
    char *end;

    if (argc == 0)
        return;
    if (per_core(argv[0]) && !(c = core_arg(&argc, argv))) {
        refuse(argv[0], "core");
        return;
    }
    if (!strcmp(argv[0], "echo")) {
        answer("echo", argc > 1 ? argv[1] : "", argc > 1 ? strlen(argv[1]) : 0);
    } else if (!strcmp(argv[0], "version")) {
        request_version();
    } else if (!strcmp(argv[0], "status")) {
        request_status(c);
    } else if (!strcmp(argv[0], "restart")) {
        int skip = argc > 1 && !strcmp(argv[1], "skip");
        if (load_and_start(c, skip))
            answer("restart", 0, 0);
        else
            refuse("restart", "verify");
    } else if (!strcmp(argv[0], "words")) {
        request_words(c);
    } else if (!strcmp(argv[0], "stack")) {
        request_stack(c);
    } else if (!strcmp(argv[0], "board")) {
        request_board();
    } else if (!strcmp(argv[0], "source")) {
        request_source(c);
    } else if (!strcmp(argv[0], "input")) {
        if (argc != 2 || !digits(argv[1]) || atoi(argv[1]) >= ncores) {
            refuse("input", "core");
            return;
        }
        input_core = atoi(argv[1]);
        answer("input", 0, 0);
    } else if (!strcmp(argv[0], "mux")) {
        if (argc != 2 || (strcmp(argv[1], "on") && strcmp(argv[1], "off"))) {
            refuse("mux", "args");
            return;
        }
        answer("mux", 0, 0);                        /* what is due goes out before it */
        mux = !strcmp(argv[1], "on");
        /* with mux on, the first output after the answer has a marker, whoever's it is (so a
           client never has to guess); with mux off only core 0's goes out, unmarked */
        out_core = mux ? -1 : 0;
    } else if (!strcmp(argv[0], "store")) {
        if (argc != 4) {
            refuse("store", "args");
            return;
        }
        payload_len = strtoul(argv[1], &end, 10);
        payload_crc = strtoul(argv[2], 0, 16);
        payload_auto = !strcmp(argv[3], "on");
        payload_core = c;
        if (*end || payload_len > SOURCE_MAX) {
            refuse("store", "length");
            return;
        }
        payload_pos = 0;
        if (payload_len)
            rx_mode = PAYLOAD;
        else
            finish_store();
    } else if (!strcmp(argv[0], "erase")) {
        send_flush();
        if (flash_erase(c->flash_base, FLASH_SECTOR) && (source_load(c), c->stored_state == 0))
            answer("erase", 0, 0);
        else
            refuse("erase", "flash");
    } else if (!strcmp(argv[0], "autostart")) {
        if (argc != 2 || (strcmp(argv[1], "on") && strcmp(argv[1], "off"))) {
            refuse("autostart", "args");
        } else if (c->stored_state != 1) {
            refuse("autostart", "none");
        } else {
            send_flush();
            c->stored.autostart = !strcmp(argv[1], "on");
            memcpy(c->sector, &c->stored, sizeof c->stored);
            if (source_write(c, c->stored.length))
                answer("autostart", 0, 0);
            else
                refuse("autostart", "flash");
        }
    } else {
        refuse(argv[0], "unknown");
    }
}

/* a request that stops arriving for 2 s is dropped */
static void receive_timeout(void)
{
    XTime now;

    XTime_GetTime(&now);
    if (rx_mode != TERMINAL && now - rx_last > REQUEST_TIMEOUT) {
        if (rx_mode == PAYLOAD)
            refuse("store", "timeout");
        rx_mode = TERMINAL;
    }
}

/* one byte from the terminal: input for the core the input points at, or part of a
   service request */
static void terminal_receive(u8 b)
{
    struct core *c = &cores[input_core];

    receive_timeout();
    XTime_GetTime(&rx_last);

    switch (rx_mode) {
    case TERMINAL:
        if (b == SOH) {
            rx_mode = LINE;
            line_len = 0;
        } else if (b == CTRL_R) {
            load_and_start(c, 0);
        } else if (c->in_head - c->in_tail < IN_SIZE) {
            c->in_ring[c->in_head++ % IN_SIZE] = b;
        }
        break;
    case LINE:
        if (b == '\n') {
            line[line_len] = 0;
            rx_mode = TERMINAL;
            request(line);
        } else if (b != '\r' && line_len < LINE_MAX) {
            line[line_len++] = b;
        }
        break;
    case PAYLOAD:
        staging[payload_pos++] = b;
        if (payload_pos == payload_len) {
            rx_mode = TERMINAL;
            finish_store();
        }
        break;
    }
}

/* ------------------------------------------------------------------------------------ */
/* The port: received bytes, FANACOM's messages apart from the terminal                 */
/* ------------------------------------------------------------------------------------ */

/* the UART's interrupt: what arrived into the ring (when it is full, the newest bytes are lost) */
static void uart_interrupt(void *unused)
{
    u32 pending = XUartPs_ReadReg(UART, XUARTPS_ISR_OFFSET);

    (void)unused;
    while (XUartPs_IsReceiveData(UART)) {
        u8 b = XUartPs_ReadReg(UART, XUARTPS_FIFO_OFFSET);
        if (rx_head - rx_tail < RX_SIZE)
            rx_ring[rx_head++ % RX_SIZE] = b;
        else
            rx_lost++;
    }
    XUartPs_WriteReg(UART, XUARTPS_ISR_OFFSET, pending);
}

static void uart_init(void)
{
    XUartPs_Config *ucfg = XUartPs_LookupConfig(XPAR_XUARTPS_0_DEVICE_ID);
    XScuGic_Config *gcfg = XScuGic_LookupConfig(XPAR_SCUGIC_SINGLE_DEVICE_ID);

    XUartPs_CfgInitialize(&uart, ucfg, ucfg->BaseAddress);
    XUartPs_SetBaudRate(&uart, BAUD);
    XUartPs_SetFifoThreshold(&uart, 32);            /* an interrupt at 32 bytes ... */
    XUartPs_SetRecvTimeout(&uart, 8);               /* ... or 32 bit times after the last */
    XScuGic_CfgInitialize(&gic, gcfg, gcfg->CpuBaseAddress);
    Xil_ExceptionRegisterHandler(XIL_EXCEPTION_ID_INT, (Xil_ExceptionHandler)XScuGic_InterruptHandler, &gic);
    XScuGic_Connect(&gic, XPAR_XUARTPS_0_INTR, uart_interrupt, 0);
    XScuGic_Enable(&gic, XPAR_XUARTPS_0_INTR);
    XUartPs_SetInterruptMask(&uart, XUARTPS_IXR_RXOVR | XUARTPS_IXR_RXFULL | XUARTPS_IXR_TOUT);
    Xil_ExceptionEnable();
}

static int forth_idle(void)
{
    return rx_mode == TERMINAL;
}

static const struct link_ops port_ops = { terminal_receive, forth_idle, analog_message, analog_refuse };

int main(void)
{
    XTime start, now;

    for (int i = 0; i < FORTH_IMAGE_WORDS; i++)
        image_checksum += forth_image[i];
    for (int k = 0; k < MAX_CORES; k++) {
        cores[k].sector = k ? sector1 : sector0;
        cores[k].last_start = "none";
    }
    /* the dual-core logic reads 2 here; a single-core bitstream reads 0, and there core 1's
       register addresses would reach core 0's */
    if ((Xil_In32(FORTH_BASE + REG_CORES) & 0xFF) == MAX_CORES)
        ncores = MAX_CORES;
    uart_init();
    link_init(&port_ops, LINK_PAUSE);

    /* the buttons are sampled every 10 ms; let BTN3 settle before deciding the autostart */
    XTime_GetTime(&start);
    do
        XTime_GetTime(&now);
    while (now - start < COUNTS_PER_SECOND / 20);

    /* the analog machine's startup patch first: a saved Forth source may use it */
    if (flash_init())
        for (int k = 0; k < ncores; k++)
            source_load(&cores[k]);
    analog_init();
    for (int k = 0; k < ncores; k++)
        load_and_start(&cores[k], 0);

    for (;;) {
        while (rx_tail != rx_head) {
            XTime_GetTime(&now);
            link_byte(rx_ring[rx_tail % RX_SIZE], now);
            rx_tail++;
        }
        XTime_GetTime(&now);
        link_poll(now);
        receive_timeout();
        pump();
        analog_drain();
    }
}
