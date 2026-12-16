// FANAHCOM on the Teensy 4.1, stage 4 (design/mcu-port.md 5, 6): one HF32 Forth core, simulated.
//
// The core is mcu/forth/hf32sim.c running the Arty's kernel image (forth_image.h, by forth/tools/hf32.py),
// in the loop between USB and the engine's register work; the frames interrupt it. Its hybrid link
// ($1002C0 ...) reaches the engine's registers between two frames, as the Arty's does; ms@ and us@ are
// the real time.
//
// The terminal and the service requests are the Arty's (hybrid/sw/src/main.c, protocol 3) for one core:
// plain bytes are Forth's input, a request starts with SOH (0x01) and ends with LF, its answer starts with
// SOH; a 0x01 or 0xA5 that Forth prints goes out doubled; Ctrl-R restarts the core. One saved source in
// the program flash's file system, fed after the kernel at power-up and at every restart unless autostart
// is off or the restart skips it. The name table (command 0x0B) goes into the core's NAMES; the stored one
// (with the startup patch) is the core's at power-up.

#include "fanahcom.h"
#include "src/hf32sim.h"
#include "src/forth_image.h"

#define FIRMWARE_NAME    "fanahcom"
#define FIRMWARE_VERSION "3.1"
#define PROTOCOL_VERSION 3
#define BOARD_NAME       "teensy-4.1"

#define SOH              0x01
#define CTRL_R           0x12
#define LINK_SOF         0xA5
#define LINE_MAX         128
#define REQUEST_TIMEOUT  2000u          // ms between two bytes of a request

#define IN_SIZE          65536u         // a whole source fits
#define SOURCE_MAGIC     0x32334648u    // "HF32"
#define SOURCE_HEADER    16u
#define SOURCE_MAX       (65536u - SOURCE_HEADER)
#define SOURCE_FILE      "/source.hf32"

#define NAMES_MAX        8192u
#define NAMES_MAGIC      0x534D414Eu    // "NAMS"
#define FNAM_MAGIC       0x4D414E46u    // "FNAM"
#define NAMES_FILE       "/names.fnam"
#define PATCH_FILE       "/patch.fpat"

#define STACK_MAX        20             // ssnap and fssnap in kernel.fs
#define SLICE_US         200            // the core's time in each pass of the loop

static hf32_shared_t shared;
static hf32_t core;
DMAMEM static uint8_t in_ring[IN_SIZE];
DMAMEM static uint8_t sector[SOURCE_HEADER + SOURCE_MAX];    // the saved source as stored
static uint8_t *const staging = patch;                       // a source on its way in: the startup patch's
                                                             // buffer, free between its transfers
static uint32_t in_head, in_tail;                            // free-running
static uint32_t feed_pos, feed_len;
static uint16_t starts;
static bool running;
static const char *last_start = "none";
static struct { uint32_t magic, length, crc, autostart; } stored;
static int stored_state;                                     // 0 none, 1 stored, 2 damaged
static uint16_t image_checksum;
static bool mux, marked;
static uint32_t out_dropped;

DMAMEM static uint8_t names_live[NAMES_MAX], names_stored[NAMES_MAX];
static uint32_t names_live_len, names_stored_len;

static enum { TERMINAL, LINE, PAYLOAD } rx_mode;
static char line[LINE_MAX + 1];
static uint32_t line_len, payload_len, payload_pos, payload_crc, rx_last;
static int payload_auto;

static uint32_t get32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

// ---- the hybrid link: the engine's registers ----

static void link_store(void *, uint32_t addr, uint32_t lo, uint32_t hi) { write_reg(addr, (uint64_t)hi << 32 | lo); }

static void link_load(void *, uint32_t addr, uint32_t *lo, uint32_t *hi)
{
    uint64_t d = read_reg(addr);
    *lo = (uint32_t)d;
    *hi = (uint32_t)(d >> 32);
}

// ---- output: Forth's bytes on the port, 0x01 and 0xA5 doubled; nothing waits for a reader ----

static uint32_t stalled_since;

// what fits into USB now; a reader that takes nothing for 100 ms loses the output (the port is closed)
static void output_pump()
{
    uint8_t buf[512];
    for (;;) {
        if (!core.tx_count)
            return;
        int room = Serial.availableForWrite();
        if (room < 8) {
            if (!stalled_since)
                stalled_since = millis() | 1;
            else if (millis() - stalled_since > 100) {
                out_dropped += core.tx_count;
                core.tx_head = (core.tx_head + core.tx_count) % HF32_TX_SIZE;
                core.tx_count = 0;
            }
            return;
        }
        stalled_since = 0;
        uint32_t n = 0;
        if (mux && !marked) {                      // with mux on, the first output after it is marked
            buf[n++] = SOH; buf[n++] = '@'; buf[n++] = '0'; buf[n++] = '\n';
            marked = true;
        }
        uint32_t limit = (uint32_t)room < sizeof buf ? (uint32_t)room : sizeof buf;
        while (core.tx_count && n + 2 <= limit) {
            uint8_t b;
            hf32_output(&core, &b, 1);
            buf[n++] = b;
            if (b == SOH || b == LINK_SOF)
                buf[n++] = b;
        }
        Serial.write(buf, n);
    }
}

// everything Forth printed so far, waiting for the port (before a service answer)
static void output_flush()
{
    uint32_t t = millis();
    while (core.tx_count && millis() - t < 1000) {
        output_pump();
        yield();
    }
    Serial.send_now();
}

static void put_str(const char *s)
{
    while (*s) {
        if (core.tx_count < HF32_TX_SIZE) {
            core.tx[(core.tx_head + core.tx_count) % HF32_TX_SIZE] = (uint8_t)*s;
            core.tx_count++;
        }
        s++;
    }
}

// ---- the saved source: a file, header (magic, length, CRC-32, autostart) and the source ----

FLASHMEM
static void source_load()
{
    stored_state = 0;
    memset(&stored, 0, sizeof stored);
    if (!fs_ok)
        return;
    File f = fs.open(SOURCE_FILE, FILE_READ);
    if (!f)
        return;
    uint32_t size = f.size();
    if (size >= SOURCE_HEADER && size <= sizeof sector && f.read(sector, size) == size) {
        memcpy(&stored, sector, sizeof stored);
        if (stored.magic == SOURCE_MAGIC)
            stored_state = stored.length == size - SOURCE_HEADER && crc32(sector + SOURCE_HEADER, stored.length) == stored.crc ? 1 : 2;
    }
    f.close();
}

FLASHMEM
static bool source_write(uint32_t length)
{
    if (!fs_ok)
        return false;
    File f = fs.open(SOURCE_FILE, FILE_WRITE_BEGIN);
    bool ok = f && f.write(sector, SOURCE_HEADER + length) == SOURCE_HEADER + length;
    if (f) {
        f.truncate(SOURCE_HEADER + length);
        f.close();
    }
    source_load();
    return ok && stored_state == 1;
}

// ---- the core ----

static void names_write(const uint8_t *t, uint32_t n) { memcpy(core.mem + FORTH_NAMES_ADDR, t, n & ~3u); }

FLASHMEM
static bool load_and_start(bool skip_autostart)
{
    char text[112];
    running = false;
    in_tail = in_head;
    feed_pos = feed_len = 0;
    last_start = "none";
    hf32_shared_init(&shared);
    shared.link_store = link_store;
    shared.link_load = link_load;
    hf32_init(&core, &shared, (const uint8_t *)forth_image, sizeof forth_image, 0);
    starts++;
    int errors = memcmp(core.mem, forth_image, sizeof forth_image) != 0;
    if (errors) {
        snprintf(text, sizeof text, "\r\n[%s] core 0: kernel image VERIFY FAILED, core stays in reset\r\n", FIRMWARE_NAME);
        put_str(text);
        return false;
    }
    snprintf(text, sizeof text, "\r\n[%s] %s, core 0, kernel %d words loaded and verified\r\n",
             FIRMWARE_NAME, FIRMWARE_VERSION, FORTH_IMAGE_WORDS);
    put_str(text);
    if (stored_state == 1 && stored.autostart) {
        if (skip_autostart) {
            last_start = "skipped";
            snprintf(text, sizeof text, "[%s] autostart skipped\r\n", FIRMWARE_NAME);
        } else {
            last_start = "fed";
            feed_len = stored.length;
            snprintf(text, sizeof text, "[%s] autostart: %lu bytes of saved source\r\n", FIRMWARE_NAME, (unsigned long)stored.length);
        }
        put_str(text);
    }
    if (names_live_len)                            // FANAHCOM: the patch's names, before it runs
        names_write(names_live, names_live_len);
    else if (names_stored_len)
        names_write(names_stored, names_stored_len);
    running = true;
    return true;
}

static uint32_t ram_read(uint32_t a) { return get32(core.mem + (a & (HF32_RAM_BYTES - 4))); }
static uint8_t ram_byte(uint32_t a) { return core.mem[a & (HF32_RAM_BYTES - 1)]; }

// the stacks QUIT copied at the last prompt; SDEPTH is -1 while it copies them: the core runs on a little
FLASHMEM
static int stack_snapshot(uint32_t *items, uint32_t *fitems, int *fdepth)
{
    for (int attempt = 0; attempt < 100; attempt++) {
        uint32_t depth = ram_read(FORTH_SDEPTH_ADDR);
        if (depth <= STACK_MAX) {
            for (uint32_t i = 0; i < depth; i++)
                items[i] = ram_read(FORTH_SSNAP_ADDR + 4 * i);
            uint32_t fd = ram_read(FORTH_FSDEPTH_ADDR);
            if (fd > STACK_MAX)
                fd = 0;
            for (uint32_t i = 0; i < fd; i++)
                fitems[i] = ram_read(FORTH_FSSNAP_ADDR + 4 * i);
            *fdepth = (int)fd;
            return (int)depth;
        }
        for (int k = 0; k < 500 && running; k++)
            hf32_step(&core);
    }
    return -1;
}

// ---- service requests ----

DMAMEM static uint8_t reply[16384];                          // the largest: the word list (the source goes from sector)

static void send_text(const char *s, uint32_t n) { Serial.write((const uint8_t *)s, n); }

static void answer_req(const char *name, const void *payload, uint32_t length)
{
    char head[64];
    output_flush();
    int n = snprintf(head, sizeof head, "%cok %s %lu\n", SOH, name, (unsigned long)length);
    send_text(head, n);
    if (length)
        Serial.write((const uint8_t *)payload, length);
    Serial.send_now();
}

static void refuse(const char *name, const char *reason)
{
    char head[64];
    output_flush();
    int n = snprintf(head, sizeof head, "%cerr %s %s\n", SOH, name, reason);
    send_text(head, n);
    Serial.send_now();
}

FLASHMEM
static void request_version()
{
    int n = snprintf((char *)reply, sizeof reply,
                     "firmware %s %s\nprotocol %d\nkernel %d %04X\ncell 32\nfloat 32\ncores 1\nboard %s\n"
                     "stream %lu %s\n",                 // the Teensy's own line: the stream's ring
                     FIRMWARE_NAME, FIRMWARE_VERSION, PROTOCOL_VERSION, FORTH_IMAGE_WORDS, image_checksum, BOARD_NAME,
                     (unsigned long)stream_samples(), stream_in_psram() ? "psram" : "ram");
    answer_req("version", reply, n);
}

FLASHMEM
static void request_status()
{
    uint32_t pending = (in_head - in_tail) + (feed_len - feed_pos) + core.rx_count;
    int n = snprintf((char *)reply, sizeof reply,
                     "state %s\npc %04lX\ninput %lu\nstarts %u\nsource %s\nlength %lu\n"
                     "crc %08lX\nautostart %s\nlast %s\ncore 0\nmailbox 0\n",
                     running ? "running" : "held", (unsigned long)(core.pc & 0x7FFF), (unsigned long)pending, starts,
                     stored_state == 1 ? "stored" : stored_state == 2 ? "damaged" : "none",
                     (unsigned long)(stored_state == 1 ? stored.length : 0),
                     (unsigned long)(stored_state == 1 ? stored.crc : 0),
                     stored_state == 1 && stored.autostart ? "on" : "off", last_start);
    answer_req("status", reply, n);
}

// the header list; links must point downwards
FLASHMEM
static void request_words()
{
    uint32_t n = snprintf((char *)reply, sizeof reply, "here %05lX\n", (unsigned long)ram_read(FORTH_DP_ADDR));
    for (uint32_t h = ram_read(FORTH_LATEST_ADDR); h != 0 && n < sizeof reply - 64;) {
        uint8_t count = ram_byte(h + 4), length = count & 0x1F;
        uint32_t link = ram_read(h);
        char flags[4];
        int f = 0;
        if (count & 0x80) flags[f++] = 'i';
        if (count & 0x40) flags[f++] = 'h';
        if (count & 0x20) flags[f++] = 'n';
        if (!f) flags[f++] = '-';
        flags[f] = 0;
        n += snprintf((char *)reply + n, sizeof reply - n, "%05lX %s ", (unsigned long)((h + 5 + length + 3) & ~3u), flags);
        for (int k = 0; k < length; k++)
            reply[n++] = ram_byte(h + 5 + k);
        reply[n++] = '\n';
        if (link >= h)
            break;
        h = link;
    }
    answer_req("words", reply, n);
}

FLASHMEM
static void request_stack()
{
    uint32_t items[STACK_MAX], fitems[STACK_MAX];
    int fdepth = 0, depth = stack_snapshot(items, fitems, &fdepth);
    if (depth < 0) {
        refuse("stack", "busy");
        return;
    }
    uint32_t n = snprintf((char *)reply, sizeof reply, "%d", depth);
    for (int i = 0; i < depth; i++)
        n += snprintf((char *)reply + n, sizeof reply - n, " %08lX", (unsigned long)items[i]);
    n += snprintf((char *)reply + n, sizeof reply - n, "\nf %d", fdepth);
    for (int i = 0; i < fdepth; i++)
        n += snprintf((char *)reply + n, sizeof reply - n, " %08lX", (unsigned long)fitems[i]);
    reply[n++] = '\n';
    answer_req("stack", reply, n);
}

FLASHMEM
static void finish_store()
{
    if (crc32(staging, payload_len) != payload_crc) {
        refuse("store", "crc");
        return;
    }
    output_flush();
    stored.magic = SOURCE_MAGIC;
    stored.length = payload_len;
    stored.crc = payload_crc;
    stored.autostart = payload_auto;
    memcpy(sector, &stored, sizeof stored);
    memcpy(sector + SOURCE_HEADER, staging, payload_len);
    if (source_write(payload_len))
        answer_req("store", 0, 0);
    else
        refuse("store", "flash");
}

FLASHMEM
static int split(char *s, char *argv[6])
{
    int argc = 0;
    for (char *t = strtok(s, " \t"); t && argc < 6; t = strtok(0, " \t"))
        argv[argc++] = t;
    return argc;
}

FLASHMEM
static bool digits(const char *s)
{
    if (!*s)
        return false;
    for (; *s; s++)
        if (*s < '0' || *s > '9')
            return false;
    return true;
}

FLASHMEM
static bool per_core(const char *name)
{
    static const char *const names[] = { "status", "restart", "words", "stack", "source", "store", "erase", "autostart", 0 };
    for (int i = 0; names[i]; i++)
        if (!strcmp(name, names[i]))
            return true;
    return false;
}

FLASHMEM
static void request(char *text)
{
    char *argv[6], *end;
    int argc = split(text, argv);
    if (argc == 0)
        return;
    TRACE(5, 0x80000100u | (uint8_t)argv[0][0] << 16 | (uint8_t)argv[0][1] << 24);
    if (per_core(argv[0]) && argc >= 2 && digits(argv[argc - 1])) {     // a trailing core number: only 0
        if (atoi(argv[argc - 1]) != 0) {
            refuse(argv[0], "core");
            return;
        }
        argc--;
    }
    if (!strcmp(argv[0], "echo")) {
        answer_req("echo", argc > 1 ? argv[1] : "", argc > 1 ? strlen(argv[1]) : 0);
    } else if (!strcmp(argv[0], "version")) {
        request_version();
    } else if (!strcmp(argv[0], "status")) {
        request_status();
    } else if (!strcmp(argv[0], "restart")) {
        bool skip = argc > 1 && !strcmp(argv[1], "skip");
        if (load_and_start(skip))
            answer_req("restart", 0, 0);
        else
            refuse("restart", "verify");
    } else if (!strcmp(argv[0], "words")) {
        request_words();
    } else if (!strcmp(argv[0], "stack")) {
        request_stack();
#ifdef FANAHCOM_HANG_TEST
    } else if (!strcmp(argv[0], "hang")) {         // the watchdog's test: interrupts off, for ever
        noInterrupts();
        for (;;) {}
#endif
    } else if (!strcmp(argv[0], "crash")) {
        answer_req("crash", crash_text, strlen(crash_text));
    } else if (!strcmp(argv[0], "board")) {
        refuse("board", "none");                   // no board view on the Teensy (yet)
    } else if (!strcmp(argv[0], "source")) {
        if (stored_state != 1)
            refuse("source", stored_state == 2 ? "damaged" : "none");
        else
            answer_req("source", sector + SOURCE_HEADER, stored.length);
    } else if (!strcmp(argv[0], "input")) {
        if (argc != 2 || !digits(argv[1]) || atoi(argv[1]) != 0)
            refuse("input", "core");
        else
            answer_req("input", 0, 0);
    } else if (!strcmp(argv[0], "mux")) {
        if (argc != 2 || (strcmp(argv[1], "on") && strcmp(argv[1], "off"))) {
            refuse("mux", "args");
            return;
        }
        answer_req("mux", 0, 0);
        mux = !strcmp(argv[1], "on");
        marked = false;
    } else if (!strcmp(argv[0], "store")) {
        if (argc != 4) {
            refuse("store", "args");
            return;
        }
        payload_len = strtoul(argv[1], &end, 10);
        payload_crc = strtoul(argv[2], 0, 16);
        payload_auto = !strcmp(argv[3], "on");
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
        output_flush();
        if (fs_ok && fs.exists(SOURCE_FILE))
            fs.remove(SOURCE_FILE);
        source_load();
        if (fs_ok && stored_state == 0)
            answer_req("erase", 0, 0);
        else
            refuse("erase", "flash");
    } else if (!strcmp(argv[0], "autostart")) {
        if (argc != 2 || (strcmp(argv[1], "on") && strcmp(argv[1], "off"))) {
            refuse("autostart", "args");
        } else if (stored_state != 1) {
            refuse("autostart", "none");
        } else {
            output_flush();
            stored.autostart = !strcmp(argv[1], "on");
            memcpy(sector, &stored, sizeof stored);
            if (source_write(stored.length))
                answer_req("autostart", 0, 0);
            else
                refuse("autostart", "flash");
        }
    } else {
        refuse(argv[0], "unknown");
    }
}

static void receive_timeout()
{
    if (rx_mode != TERMINAL && millis() - rx_last > REQUEST_TIMEOUT) {
        if (rx_mode == PAYLOAD)
            refuse("store", "timeout");
        rx_mode = TERMINAL;
    }
}

void forth_byte(uint8_t b)
{
    receive_timeout();
    rx_last = millis();
    switch (rx_mode) {
    case TERMINAL:
        if (b == SOH) {
            rx_mode = LINE;
            line_len = 0;
        } else if (b == CTRL_R) {
            load_and_start(false);
        } else if (in_head - in_tail < IN_SIZE) {
            in_ring[in_head++ % IN_SIZE] = b;
        }
        break;
    case LINE:
        if (b == '\n') {
            line[line_len] = 0;
            rx_mode = TERMINAL;
            request(line);
        } else if (b != '\r' && line_len < LINE_MAX) {
            line[line_len++] = (char)b;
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

int forth_idle() { return rx_mode == TERMINAL; }

// ---- the name table (command 0x0B): 0 load into the core, 1 store with the startup patch, 2 clear the stored ----

FLASHMEM
static bool names_valid(const uint8_t *t, uint32_t n)
{
    return n >= 16 && n <= NAMES_MAX && get32(t) == NAMES_MAGIC && get32(t + 4) <= (NAMES_MAX - 16) / 32
           && 16 + 32 * get32(t + 4) == n;
}

FLASHMEM
void names_clear_stored()
{
    if (fs_ok && fs.exists(NAMES_FILE))
        fs.remove(NAMES_FILE);
    names_stored_len = 0;
}

FLASHMEM
void names_message(const uint8_t *p, uint32_t n)
{
    if (n < 1) { answer(0x0B, BAD_LENGTH); return; }
    switch (p[0]) {
    case 0:
        if (!names_valid(p + 1, n - 1)) { answer(0x0B, BAD_LENGTH); return; }
        memcpy(names_live, p + 1, n - 1);
        names_live_len = n - 1;
        if (running)
            names_write(names_live, names_live_len);    // between two instructions: never half a table
        answer(0x0B, OK);
        return;
    case 1: {
        if (!names_valid(p + 1, n - 1)) { answer(0x0B, BAD_LENGTH); return; }
        uint32_t len = n - 1;
        uint32_t h[4] = { FNAM_MAGIC, len, crc32(p + 1, len), 0 };
        names_stored_len = 0;
        bool ok = fs_ok;
        if (ok) {
            File f = fs.open(NAMES_FILE, FILE_WRITE_BEGIN);
            ok = f && f.write((const uint8_t *)h, 16) == 16 && f.write(p + 1, len) == len;
            if (f) {
                f.truncate(16 + len);
                f.close();
            }
        }
        if (ok) {
            File r = fs.open(NAMES_FILE, FILE_READ);
            uint8_t back[16];
            ok = r && r.size() == 16 + len && r.read(back, 16) == 16 && !memcmp(back, h, 16)
                 && r.read(names_stored, len) == len && !memcmp(names_stored, p + 1, len);
            if (r)
                r.close();
        }
        if (ok)
            names_stored_len = len;
        answer(0x0B, ok ? OK : FLASH_FAILED);
        return;
    }
    case 2:
        names_clear_stored();
        answer(0x0B, fs_ok ? OK : FLASH_FAILED);
        return;
    default:
        answer(0x0B, UNKNOWN);
        return;
    }
}

// the stored table, when the flash holds one and a startup patch with it
FLASHMEM
static void names_read_stored()
{
    names_stored_len = 0;
    if (!fs_ok || !fs.exists(PATCH_FILE))
        return;
    File f = fs.open(NAMES_FILE, FILE_READ);
    if (!f)
        return;
    uint8_t h[16];
    if (f.read(h, 16) == 16 && get32(h) == FNAM_MAGIC && get32(h + 4) <= NAMES_MAX && f.size() == 16 + get32(h + 4)) {
        uint32_t len = get32(h + 4);
        if (f.read(names_stored, len) == len && crc32(names_stored, len) == get32(h + 8) && names_valid(names_stored, len))
            names_stored_len = len;
    }
    f.close();
}

// ---- setup and the loop's share ----

FLASHMEM
void forth_setup()
{
    for (uint32_t i = 0; i < FORTH_IMAGE_WORDS; i++)
        image_checksum += (uint16_t)forth_image[i];
    names_read_stored();
    source_load();
    load_and_start(false);
    if (crash_text[0]) {                           // the last run stopped: say where (fanahcom_main.cpp)
        put_str("\r\n[fanahcom] the last run stopped:\r\n");
        for (char *s = crash_text; *s; s++) {
            char c[3] = { *s, 0, 0 };
            if (*s == '\n') { c[0] = '\r'; c[1] = '\n'; }
            put_str(c);
        }
    }
}

void forth_loop()
{
    TRACE(5, 0x80000001u);
    receive_timeout();
    // the autostart feed and the input ring into the core's input
    while (feed_pos < feed_len && in_head - in_tail < IN_SIZE)
        in_ring[in_head++ % IN_SIZE] = sector[SOURCE_HEADER + feed_pos++];
    while (in_tail != in_head && core.rx_count < HF32_RX_SIZE) {
        uint8_t b = in_ring[in_tail % IN_SIZE];
        if (!hf32_input(&core, &b, 1))
            break;
        in_tail++;
    }
    // the core's slice; it waits while its output has no room (an instruction prints one byte at most)
    TRACE(5, 0x80000002u);
    if (running) {
        uint32_t t0 = micros();
        while (core.tx_count < HF32_TX_SIZE - 1) {
            for (int k = 0; k < 256 && core.tx_count < HF32_TX_SIZE - 1; k++)
                hf32_step(&core);
            if (micros() - t0 >= SLICE_US)
                break;
        }
        TRACE(6, core.pc);
    }
    TRACE(5, 0x80000003u);
    output_pump();
    TRACE(5, 3);
}
