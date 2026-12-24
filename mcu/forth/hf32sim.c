/*
 * The HF32 simulator: forth/tools/hf32.py's Machine in C, line by line (see hf32sim.h).
 */
#include "hf32sim.h"
#include <string.h>

#define M32       0xFFFFFFFFu
#define QNAN      0x7FC00000u
#define MAIL      (HF32_IO_BASE + 0x50u)
#define SHM_BIT   0x1000u

/* Shield pins 0..19, 26..41 and 42..47; IO pins have pull-ups, A0..A5 (14..19) read low */
#define PIN_EXISTS 0xFFFFFC0FFFFFULL
#define PIN_IDLE   0xFFFFFC003FFFULL

static const uint16_t XADC_SIM[][2] = {
    {0x00, 2585}, {0x01, 1365}, {0x02, 2457}, {0x06, 1365}, {0x0D, 1365}, {0x0E, 2457},
    {0x0F, 2048}, {0x11, 2035}, {0x19, 4071}, {0x1C, 1024},
};

/* ---- floating point (rtl/hf32_mcu.v, as hf32.py) ------------------------------------------ */

typedef struct { uint32_t s; int32_t e; uint64_t m; int z, inf, nan; } fparts_t;

static fparts_t f_parts(uint32_t x)
{
    fparts_t p;
    uint32_t e = (x >> 23) & 0xFF, f = x & 0x7FFFFF;
    p.s = x >> 31;
    p.e = (int32_t)e;
    p.m = 0x800000u | f;
    p.z = e == 0;
    p.inf = e == 0xFF && f == 0;
    p.nan = e == 0xFF && f != 0;
    return p;
}

static int bit_length(uint64_t m)
{
    int n = 0;
    while (m) { n++; m >>= 1; }
    return n;
}

/* m * 2^(e - 127) / 2^48, m 50 bits with a sticky bit 0: normalize, round, pack. */
static uint32_t norm_round(uint32_t s, int32_t e, uint64_t m)
{
    if (m == 0)
        return 0;
    if (m >> 49) {
        m = ((m >> 2) << 1) | (((m >> 1) | m) & 1);
        e += 1;
    } else {
        int lz = 48 - (bit_length(m) - 1);
        m = (m << lz) & ((1ULL << 50) - 1);
        e -= lz;
    }
    uint64_t mant = m >> 25;
    if (((m >> 24) & 1) && ((m & 0xFFFFFF) || (mant & 1)))
        mant += 1;
    if (mant >> 24)
        e += 1;
    if (e >= 255)
        return (s << 31) | 0x7F800000u;
    if (e <= 0)
        return s << 31;
    return (s << 31) | ((uint32_t)e << 23) | (uint32_t)(mant & 0x7FFFFF);
}

uint32_t hf32_f_add(uint32_t a, uint32_t b, int sub)
{
    fparts_t A = f_parts(a), B = f_parts(b);
    B.s ^= (uint32_t)(sub != 0);
    if (A.nan || B.nan)
        return QNAN;
    if (A.inf && B.inf)
        return A.s == B.s ? a : QNAN;
    if (A.inf)
        return a;
    if (B.inf)
        return (B.s << 31) | (b & 0x7FFFFFFF);
    if (A.z && B.z)
        return (A.s & B.s) << 31;
    if (A.z)
        return (B.s << 31) | (b & 0x7FFFFFFF);
    if (B.z)
        return a;
    int a_ge = (a & 0x7FFFFFFF) >= (b & 0x7FFFFFFF);
    uint32_t s = a_ge ? A.s : B.s;
    int32_t e = a_ge ? A.e : B.e;
    uint64_t big = a_ge ? A.m : B.m, small = a_ge ? B.m : A.m;
    int32_t d = A.e > B.e ? A.e - B.e : B.e - A.e;
    uint64_t add_a = big << 25, add_b = small << 25;
    if (d >= 50)
        add_b = 1;
    else
        add_b = (add_b >> d) | ((add_b & ((1ULL << d) - 1)) ? 1 : 0);
    uint64_t m = A.s != B.s ? add_a - add_b : add_a + add_b;
    return norm_round(s, e, m);
}

uint32_t hf32_f_mul(uint32_t a, uint32_t b)
{
    fparts_t A = f_parts(a), B = f_parts(b);
    uint32_t s = A.s ^ B.s;
    if (A.nan || B.nan || (A.inf && B.z) || (A.z && B.inf))
        return QNAN;
    if (A.inf || B.inf)
        return (s << 31) | 0x7F800000u;
    if (A.z || B.z)
        return s << 31;
    return norm_round(s, A.e + B.e - 127, (A.m * B.m) << 2);
}

uint32_t hf32_f_div(uint32_t a, uint32_t b)
{
    fparts_t A = f_parts(a), B = f_parts(b);
    uint32_t s = A.s ^ B.s;
    if (A.nan || B.nan || (A.inf && B.inf) || (A.z && B.z))
        return QNAN;
    if (A.inf || B.z)
        return (s << 31) | 0x7F800000u;
    if (B.inf || A.z)
        return s << 31;
    uint64_t rem = A.m, q = 0, sub = 0;
    for (int k = 0; k < 27; k++) {
        int ge = rem >= B.m;
        sub = ge ? rem - B.m : rem;
        q = ((q << 1) | (uint64_t)ge) & ((1ULL << 27) - 1);
        rem = (sub & 0xFFFFFF) << 1;
    }
    return norm_round(s, A.e - B.e + 127, (q << 22) | (sub ? 1 : 0));
}

uint32_t hf32_f_sqrt(uint32_t a)
{
    fparts_t A = f_parts(a);
    if (A.nan)
        return QNAN;
    if (A.z)
        return A.s << 31;
    if (A.s)
        return QNAN;
    if (A.inf)
        return a;
    uint64_t rad = (A.e & 1) ? (A.m << 29) : (A.m << 28);
    uint64_t srem = 0, q = 0, sub = 0;
    for (int k = 0; k < 27; k++) {
        uint64_t rem2 = (srem << 2) | ((rad >> 52) & 3);
        uint64_t trial = (q << 2) | 1;
        int ge = rem2 >= trial;
        sub = ge ? rem2 - trial : rem2;
        q = ((q << 1) | (uint64_t)ge) & ((1ULL << 27) - 1);
        srem = sub & ((1ULL << 30) - 1);
        rad = (rad << 2) & ((1ULL << 54) - 1);
    }
    return norm_round(0, (A.e >> 1) + 64, (q << 22) | (sub ? 1 : 0));
}

static uint32_t i_to_f(uint32_t a)
{
    if (a == 0)
        return 0;
    uint32_t s = a >> 31;
    uint32_t mag = s ? (0u - a) : a;
    return norm_round(s, 158, (uint64_t)mag << 17);
}

static uint32_t f_to_i(uint32_t a)
{
    fparts_t A = f_parts(a);
    if (A.nan || A.z || A.e < 127)
        return 0;
    if (A.e >= 158)
        return A.s ? 0x80000000u : 0x7FFFFFFFu;
    uint32_t mag = (uint32_t)(((A.m << (A.e - 127)) >> 23) & M32);
    return A.s ? 0u - mag : mag;
}

static uint32_t f_trunc(uint32_t a)
{
    fparts_t A = f_parts(a);
    if (A.nan)
        return QNAN;
    if (A.z || A.e < 127)
        return A.s << 31;
    if (A.e >= 150)
        return a;
    return a & ~((1u << (150 - A.e)) - 1);
}

/* (FN < FT, FN = FT, FT < 0, FT = 0) as the CPU's compare ops see them. */
static int f_cmp(uint32_t n, uint32_t t, int which)
{
    uint32_t te = (t >> 23) & 0xFF, ne = (n >> 23) & 0xFF;
    int tn = te == 0xFF && (t & 0x7FFFFF), nn = ne == 0xFF && (n & 0x7FFFFF);
    uint32_t tmag = te == 0 ? 0 : t & 0x7FFFFFFF, nmag = ne == 0 ? 0 : n & 0x7FFFFFFF;
    int tneg = (t >> 31) && tmag != 0, nneg = (n >> 31) && nmag != 0;
    int ok = !tn && !nn, lt;
    if (nneg != tneg)
        lt = nneg;
    else
        lt = nneg ? nmag > tmag : nmag < tmag;
    switch (which) {
    case 0: return ok && lt;
    case 1: return ok && nneg == tneg && nmag == tmag;
    case 2: return tneg && !tn;
    default: return tmag == 0;
    }
}

/* The divider (op 33): NN:N / T as (remainder, quotient), restoring, 32 bits of the remainder kept. */
static uint32_t um_div(uint32_t lo, uint32_t hi, uint32_t d, uint32_t *rem)
{
    uint64_t r = hi;
    for (int k = 0; k < 32; k++) {
        uint64_t x = (r << 1) | (lo >> 31);
        lo <<= 1;
        if (x >= d) {
            x -= d;
            lo |= 1;
        }
        r = x & M32;
    }
    *rem = (uint32_t)r;
    return lo;
}

/* ---- the board ----------------------------------------------------------------------------- */

/* The ISS's register file behind the link: an engine address reads what was last written to it.
 * 64K entries on the PC; a board build sets HF32_LINK_REGS smaller (or gives its own callbacks). */
#ifndef HF32_LINK_REGS
#define HF32_LINK_REGS 65536u
#endif
static uint32_t link_regs_lo[HF32_LINK_REGS], link_regs_hi[HF32_LINK_REGS];

static void default_store(void *ctx, uint32_t addr, uint32_t lo, uint32_t hi)
{
    (void)ctx;
    link_regs_lo[addr % HF32_LINK_REGS] = lo;
    link_regs_hi[addr % HF32_LINK_REGS] = hi;
}

static void default_load(void *ctx, uint32_t addr, uint32_t *lo, uint32_t *hi)
{
    (void)ctx;
    *lo = link_regs_lo[addr % HF32_LINK_REGS];
    *hi = link_regs_hi[addr % HF32_LINK_REGS];
}

void hf32_shared_init(hf32_shared_t *sh)
{
    memset(sh, 0, sizeof *sh);
    memset(sh->locks, -1, sizeof sh->locks);
    memset(sh->pin_core, -1, sizeof sh->pin_core);
    memset(sh->units, -1, sizeof sh->units);
    for (int u = 0; u < 2; u++) {
        sh->uart_regs[u][2] = 434;
        sh->spi_regs[u][3] = 25;
    }
    sh->i2c_regs[1] = 125;
    sh->tone_regs[2] = 32768;
    sh->link_store = default_store;
    sh->link_load = default_load;
}

void hf32_init(hf32_t *m, hf32_shared_t *sh, const uint8_t *image, uint32_t bytes, uint32_t core)
{
    memset(m, 0, sizeof *m);
    if (bytes > HF32_RAM_BYTES)
        bytes = HF32_RAM_BYTES;
    memcpy(m->mem, image, bytes);
    m->sh = sh;
    m->core = core;
    for (unsigned k = 0; k < sizeof XADC_SIM / sizeof XADC_SIM[0]; k++)
        m->xadc[XADC_SIM[k][0]] = (uint32_t)XADC_SIM[k][1] << 4;
}

uint32_t hf32_input(hf32_t *m, const uint8_t *data, uint32_t n)
{
    uint32_t k = 0;
    for (; k < n && m->rx_count < HF32_RX_SIZE; k++, m->rx_count++)
        m->rx[(m->rx_head + m->rx_count) % HF32_RX_SIZE] = data[k];
    return k;
}

uint32_t hf32_output(hf32_t *m, uint8_t *data, uint32_t max)
{
    uint32_t k = 0;
    for (; k < max && m->tx_count; k++, m->tx_count--) {
        data[k] = m->tx[m->tx_head];
        m->tx_head = (m->tx_head + 1) % HF32_TX_SIZE;
    }
    return k;
}

int hf32_done(const hf32_t *m, uint64_t idle_limit) { return m->rx_count == 0 && m->idle_reads > idle_limit; }

static void tx_put(hf32_t *m, uint8_t b)
{
    if (m->tx_count < HF32_TX_SIZE) {
        m->tx[(m->tx_head + m->tx_count) % HF32_TX_SIZE] = b;
        m->tx_count++;
    }
}

static uint64_t pwm_pins(const hf32_shared_t *sh, uint64_t *level)
{
    uint64_t owns = 0;
    *level = 0;
    for (int c = 0; c < 4; c++) {
        uint32_t duty = sh->pwm[c][2], control = sh->pwm[c][3];
        if (control & 0x8000) {
            uint64_t bit = 1ULL << (control & 0x3F);
            owns |= bit;
            if (duty == 0xFFFF)
                *level |= bit;
        }
    }
    return owns;
}

static uint64_t pins(const hf32_shared_t *sh)
{
    uint64_t level, owns = pwm_pins(sh, &level);
    uint64_t out = (sh->pin_out & ~owns) | (level & owns);
    uint64_t drive = sh->pin_dir | owns;
    return ((out & drive) | (PIN_IDLE & ~drive)) & PIN_EXISTS;
}

static uint32_t io_read(hf32_t *m, uint32_t k)
{
    hf32_shared_t *sh = m->sh;
    if (k >> 5 == 1)
        return m->xadc[k & 31];
    if (k >> 4 == 4) {
        const uint32_t *ch = sh->pwm[(k >> 2) & 3];
        switch (k & 3) {
        case 0: return ch[1] & 0xFFFF;
        case 1: return ch[1] >> 16;
        case 2: return ch[2];
        default: return ch[3];
        }
    }
    if (k >> 4 == 6)
        return 0;                                    /* pattern generator: idle */
    if (k == 20)
        return sh->mail_count[m->core] ? sh->mail[m->core][sh->mail_head[m->core]] : 0;
    if (k == 21)
        return (sh->mail_count[m->core] ? 1u : 0u) | (sh->mail_count[1 - m->core] < 32 ? 2u : 0u);
    if (k == 22)
        return sh->leds;
    if (k >= 24 && k < 32) {
        int holder = sh->locks[k - 24];
        return holder < 0 ? 0 : (uint32_t)holder == m->core ? 1 : 2;
    }
    int port = (int)((k >> 2) & 7) - 2;
    if (k >> 5 == 0 && port >= 0 && port <= 2) {
        int shift = 16 * port;
        uint64_t vec;
        switch (k & 3) {
        case 0: vec = pins(sh); break;
        case 1: vec = sh->pin_out; break;
        case 2: vec = sh->pin_dir; break;
        default: vec = 0; break;
        }
        return (uint32_t)(((vec & PIN_EXISTS) >> shift) & 0xFFFF);
    }
    if (k >> 3)
        return 0;
    switch (k) {
    case 0: return m->rx_count ? m->rx[m->rx_head] : 0;
    case 1:
        if (!m->rx_count)
            m->idle_reads++;
        return (m->rx_count ? 1u : 0u) | 2u;
    case 2: return sh->leds;
    case 3: return m->buttons;
    case 4: return sh->rgb;
#ifdef HF32_MS_NOW
    case 5: return HF32_MS_NOW();                    /* a board build: the real milliseconds and microseconds */
    case 6: return HF32_US_NOW();
#else
    case 5: return m->ms;
    case 6: return (uint32_t)(m->steps / 50);       /* nominal: 50 instructions per us */
#endif
    case 7: return m->core;
    }
    return 0;
}

static uint32_t io_read_hi(hf32_t *m, uint32_t k)
{
    hf32_shared_t *sh = m->sh;
    if (k >= 64 && k < 112) {                        /* pin owners */
        uint32_t n = k - 64;
        if (n >= 48 || sh->pin_core[n] < 0)
            return 0;
        return sh->pin_id[n] + ((uint32_t)sh->pin_core[n] != m->core ? 16u : 0u);
    }
    if (k >= 112 && k < 128) {                       /* peripheral owners */
        int o = sh->units[k - 112];
        return o < 0 ? 0 : (uint32_t)o == m->core ? 1 : 2;
    }
    if (k < 8) {                                     /* UART 0, 1 */
        uint32_t u = k >> 2, r = k & 3;
        if (r == 0) {
            if (!sh->uart_count[u])
                return 0;
            uint8_t b = sh->uart_rx[u][sh->uart_head[u]];
            sh->uart_head[u] = (uint16_t)((sh->uart_head[u] + 1) % 256);
            sh->uart_count[u]--;
            return 0x100u | b;
        }
        if (r == 1)
            return (sh->uart_count[u] ? 1u : 0u) | 2u | 4u;
        return sh->uart_regs[u][r];
    }
    if (k >= 8 && k < 24) {                          /* SPI 0, 1 */
        uint32_t r = k & 7;
        return r == 1 ? 0 : sh->spi_regs[(k - 8) >> 3][r];
    }
    if (k >= 24 && k < 28)                           /* I2C: never busy, no ACK */
        return k > 24 ? sh->i2c_regs[k - 24] : 0;
    if (k >= 32 && k < 34)
        return sh->dds_regs[k - 32];
    if (k >= 40 && k < 44)
        return sh->tone_regs[k - 40];
    if (k >= 48 && k < 54) {                         /* the hybrid link ($1002C0 ..) */
        static const int map[6] = {0, 1, 2, -1, 3, 4};
        return map[k - 48] < 0 ? 0 : m->link[map[k - 48]];
    }
    return 0;
}

static uint32_t rd32(hf32_t *m, uint32_t a)
{
    if ((a & HF32_IO_BASE) && (a & SHM_BIT)) {
        a &= 0xFFC;
        const uint8_t *p = &m->sh->shm[a];
        return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
    }
    if (a & HF32_IO_BASE) {
        uint32_t k = (a >> 2) & 0xFF;
        return k < 128 ? io_read(m, k) : io_read_hi(m, k - 128);
    }
    a &= HF32_RAM_BYTES - 4;
    const uint8_t *p = &m->mem[a];
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void store_hi(hf32_t *m, uint32_t k, uint32_t v)
{
    hf32_shared_t *sh = m->sh;
    if (k >= 64 && k < 112) {
        uint32_t n = k - 64, idv = v & 15;
        if (n < 48) {
            int oc = sh->pin_core[n];
            if (idv && (oc < 0 || (uint32_t)oc == m->core)) {
                sh->pin_core[n] = (int8_t)m->core;
                sh->pin_id[n] = (uint8_t)idv;
            } else if (!idv && oc >= 0 && (uint32_t)oc == m->core) {
                sh->pin_core[n] = -1;
            }
        }
        return;
    }
    if (k >= 112 && k < 128) {
        uint32_t u = k - 112;
        int o = sh->units[u];
        if (v & 1) {
            if (o < 0)
                sh->units[u] = (int8_t)m->core;
        } else if (o >= 0 && (uint32_t)o == m->core) {
            sh->units[u] = -1;
        }
        return;
    }
    if (k < 8) {
        uint32_t u = k >> 2, r = k & 3;
        if (r == 0) {
            if ((sh->uart_regs[u][3] & 0x8000) && (sh->uart_regs[1 - u][3] & 0x8000) && sh->uart_count[1 - u] < 256) {
                uint32_t w = 1 - u;
                sh->uart_rx[w][(sh->uart_head[w] + sh->uart_count[w]) % 256] = (uint8_t)v;
                sh->uart_count[w]++;
            }
        } else if (r > 1) {
            sh->uart_regs[u][r] = v;
        }
    } else if (k >= 8 && k < 24) {
        uint32_t *regs = sh->spi_regs[(k - 8) >> 3], r = k & 7;
        if (r == 0) {
            uint32_t width = (regs[2] >> 4) & 3;
            regs[0] = v & (width == 0 ? 0xFFu : width == 1 ? 0xFFFFu : M32);
        } else {
            regs[r] = v;
        }
    } else if (k >= 24 && k < 28) {
        sh->i2c_regs[k - 24] = v;
    } else if (k >= 32 && k < 34) {
        sh->dds_regs[k - 32] = v;
    } else if (k >= 40 && k < 44) {
        sh->tone_regs[k - 40] = v;
    } else if (k >= 48 && k < 52) {
        uint32_t *lk = m->link;
        if (k == 48) {
            lk[0] = v & 0xFFFF;
        } else if (k == 49) {
            lk[1] = v;
        } else if (k == 50) {
            lk[2] = v;
            sh->link_store(sh->link_ctx, lk[0], lk[1], lk[2]);
        } else {
            sh->link_load(sh->link_ctx, lk[0], &lk[3], &lk[4]);
        }
    }
}

static void store(hf32_t *m, uint32_t a, uint32_t v, int byte)
{
    hf32_shared_t *sh = m->sh;
    if ((a & HF32_IO_BASE) && (a & SHM_BIT)) {
        a &= 0xFFF;
        if (byte) {
            sh->shm[a] = (uint8_t)v;
        } else {
            a &= 0xFFC;
            sh->shm[a] = (uint8_t)v; sh->shm[a + 1] = (uint8_t)(v >> 8);
            sh->shm[a + 2] = (uint8_t)(v >> 16); sh->shm[a + 3] = (uint8_t)(v >> 24);
        }
        return;
    }
    if (a & HF32_IO_BASE) {
        if ((a >> 2) & 0x80) {
            store_hi(m, ((a >> 2) & 0xFF) - 128, v);
            return;
        }
        uint32_t k = (a >> 2) & 0x7F;
        if (k >> 4 == 4) {
            uint32_t *ch = sh->pwm[(k >> 2) & 3], sel = k & 3;
            v &= 0xFFFF;
            if (sel == 0)
                ch[0] = v;
            else if (sel == 1)
                ch[1] = (v << 16) | ch[0];
            else
                ch[sel] = v;
            return;
        }
        if (k >= 80 && k < 95) {
            uint32_t port, sel;
            if (k < 92) {
                port = (k - 80) >> 2;
                sel = k & 3;
            } else {
                port = k - 92;
                sel = 4;
            }
            uint64_t bits = (uint64_t)(v & 0xFFFF) << (16 * port);
            switch (sel) {
            case 0: sh->pin_out |= bits; break;
            case 1: sh->pin_out &= ~bits; break;
            case 2: sh->pin_dir |= bits; break;
            case 3: sh->pin_dir &= ~bits; break;
            default: sh->pin_out ^= bits; break;
            }
            return;
        }
        if (k == 20) {
            uint32_t o = 1 - m->core;
            if (sh->mail_count[o] < 32) {
                sh->mail[o][(sh->mail_head[o] + sh->mail_count[o]) % 32] = v;
                sh->mail_count[o]++;
            }
            return;
        }
        if (k == 22) {                               /* LED change: on, off, toggle at once */
            sh->leds = (((sh->leds | (v & 0xF)) & ~(v >> 4) & 0xF) ^ ((v >> 8) & 0xF));
            return;
        }
        if (k >= 24 && k < 32) {
            uint32_t n = k - 24;
            if (v & 1) {
                if (sh->locks[n] < 0)
                    sh->locks[n] = (int8_t)m->core;
            } else if (sh->locks[n] >= 0 && (uint32_t)sh->locks[n] == m->core) {
                sh->locks[n] = -1;
            }
            return;
        }
        int port = (int)((k >> 2) & 7) - 2;
        if (k >> 5 == 0 && port >= 0 && port <= 2) {
            int shift = 16 * port;
            uint64_t mask = 0xFFFFULL << shift;
            if ((k & 3) == 1)
                sh->pin_out = (sh->pin_out & ~mask) | ((uint64_t)(v & 0xFFFF) << shift);
            else if ((k & 3) == 2)
                sh->pin_dir = (sh->pin_dir & ~mask) | ((uint64_t)(v & 0xFFFF) << shift);
            return;
        }
        if (k >> 3)
            return;
        if (k == 0)
            tx_put(m, (uint8_t)v);
        else if (k == 2)
            sh->leds = v & 0xF;
        else if (k == 4)
            sh->rgb = v & 0x3F;
        return;
    }
    if (byte) {
        m->mem[a & (HF32_RAM_BYTES - 1)] = (uint8_t)v;
    } else {
        a &= HF32_RAM_BYTES - 4;
        m->mem[a] = (uint8_t)v; m->mem[a + 1] = (uint8_t)(v >> 8);
        m->mem[a + 2] = (uint8_t)(v >> 16); m->mem[a + 3] = (uint8_t)(v >> 24);
    }
}

/* An instruction used [t]: the reads that remove what they read. */
static void consumed(hf32_t *m, uint32_t t)
{
    hf32_shared_t *sh = m->sh;
    if (t == HF32_IO_BASE && m->rx_count) {
        m->rx_head = (m->rx_head + 1) % HF32_RX_SIZE;
        m->rx_count--;
    } else if (t == MAIL && sh->mail_count[m->core]) {
        sh->mail_head[m->core] = (uint8_t)((sh->mail_head[m->core] + 1) % 32);
        sh->mail_count[m->core]--;
    }
}

static const int DELTAS[4] = {0, 1, -2, -1};

void hf32_step(hf32_t *m)
{
    uint32_t a = (m->pc << 2) & (HF32_RAM_BYTES - 4);
    const uint8_t *p = &m->mem[a];
    uint32_t insn = p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
    uint32_t t = m->t, n = m->ds[m->dsp], r = m->rs[m->rsp];
    uint32_t ft = m->ft, fn = m->fs[m->fsp];
    uint32_t pc1 = (m->pc + 1) & 0x7FFF;
    m->steps++;
#ifndef HF32_MS_NOW
    if (++m->ms_count == 100) {                      /* nominal timer: 1 ms per 100 instructions */
        m->ms_count = 0;
        m->ms++;
    }
#endif

    if (insn & 0x80000000u) {
        m->dsp = (m->dsp + 1) & 31;
        m->ds[m->dsp] = t;
        m->t = insn & 0x7FFFFFFF;
        m->pc = pc1;
        return;
    }
    uint32_t kind = (insn >> 29) & 3, target = insn & 0x7FFF;
    if (kind == 0) {
        m->pc = target;
        return;
    }
    if (kind == 1) {
        m->t = n;
        m->dsp = (m->dsp - 1) & 31;
        m->pc = t == 0 ? target : pc1;
        return;
    }
    if (kind == 2) {
        m->rsp = (m->rsp + 1) & 31;
        m->rs[m->rsp] = pc1 << 2;
        m->pc = target;
        return;
    }
    uint32_t op = (insn >> 22) & 63, fop = (insn >> 6) & 31, v;
    switch (op) {
    case 0:  v = t; break;
    case 1:  v = n; break;
    case 2:  v = n + t; break;
    case 3:  v = n & t; break;
    case 4:  v = n | t; break;
    case 5:  v = n ^ t; break;
    case 6:  v = ~t; break;
    case 7:  v = n == t ? M32 : 0; break;
    case 8:  v = (int32_t)n < (int32_t)t ? M32 : 0; break;
    case 9:  v = n < t ? M32 : 0; break;
    case 10: v = t > 31 ? 0 : n >> t; break;
    case 11: v = t > 31 ? 0 : n << t; break;
    case 12: v = r; break;
    case 13:
        v = rd32(m, t & ~3u);
        consumed(m, t);
        break;
    case 14: {
        uint32_t w = rd32(m, t & ~3u);
        v = (w >> (8 * (t & 3))) & 0xFF;
        consumed(m, t);
        break;
    }
    case 15: v = m->dsp; break;
    case 16: v = n - t; break;
    case 17: v = t + 1; break;
    case 18: v = t - 1; break;
    case 19: v = t == 0 ? M32 : 0; break;
    case 20: v = (t & 0x80000000u) ? M32 : 0; break;
    case 21: v = n * t; break;
    case 22: v = (t >> 1) | (t & 0x80000000u); break;
    case 23: v = 0u - t; break;
    case 24: v = (uint32_t)(((uint64_t)n * t) >> 32); break;
    case 25: v = t > 31 ? ((n >> 31) ? M32 : 0) : (uint32_t)((int32_t)n >> t); break;
    case 26: v = ft; break;
    case 27: case 28: case 29: case 30: v = f_cmp(fn, ft, (int)op - 27) ? M32 : 0; break;
    case 31: v = f_to_i(ft); break;
    case 32: v = m->fsp; break;
    case 33: v = um_div(m->ds[(m->dsp - 1) & 31], n, t, &m->urem); break;
    case 34: v = m->urem; break;
    default: v = t; break;
    }

    uint32_t fv;
    switch (fop) {
    case 0:  fv = ft; break;
    case 1:  fv = fn; break;
    case 2:  fv = t; break;
    case 3:
        fv = rd32(m, t & ~3u);
        consumed(m, t);
        break;
    case 4:  fv = hf32_f_add(fn, ft, 0); break;
    case 5:  fv = hf32_f_add(fn, ft, 1); break;
    case 6:  fv = hf32_f_mul(fn, ft); break;
    case 7:  fv = hf32_f_div(fn, ft); break;
    case 8:  fv = hf32_f_sqrt(ft); break;
    case 9:  fv = i_to_f(t); break;
    case 10: fv = ft ^ 0x80000000u; break;
    case 11: fv = ft & 0x7FFFFFFF; break;
    case 12: fv = f_trunc(ft); break;
    default: fv = ft; break;
    }

    if (insn & 0x00100000u)
        store(m, t, n, (insn & 0x00080000u) != 0);
    if (insn & 0x00004000u)
        store(m, t, ft, 0);
    int dd = DELTAS[(insn >> 15) & 3], rd = DELTAS[(insn >> 17) & 3], fd = DELTAS[(insn >> 11) & 3];
    uint32_t new_dsp = (m->dsp + (uint32_t)dd) & 31, new_rsp = (m->rsp + (uint32_t)rd) & 31, new_fsp = (m->fsp + (uint32_t)fd) & 31;
    if ((insn & 0x00200000u) || dd == 1)
        m->ds[new_dsp] = t;
    if (rd == 1)
        m->rs[new_rsp] = t;
    if ((insn & 0x00002000u) || fd == 1)
        m->fs[new_fsp] = ft;
    m->pc = (insn & 0x10000000u) ? (r >> 2) & 0x7FFF : pc1;
    m->dsp = new_dsp;
    m->rsp = new_rsp;
    m->fsp = new_fsp;
    m->t = v;
    m->ft = fv;
}

/* The common instructions with the state in local variables; whatever touches the float stack or the I/O space, and
   the rare operations, go to hf32_step. (Little-endian processors: the PC, the Teensy, the Pico.) */
#define F_BITS 0x00007FC0u                           /* the float operation, its stack and the store of FT */

static inline uint32_t ld32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static inline void st32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }

uint32_t hf32_run(hf32_t *m, uint32_t count)
{
    uint8_t *const mem = m->mem;
    uint32_t *const ds = m->ds, *const rs = m->rs;
    uint32_t pc = m->pc, t = m->t, dsp = m->dsp, rsp = m->rsp, k = 0, synced = 0;

    while (k < count) {
        uint32_t insn = ld32(mem + ((pc << 2) & (HF32_RAM_BYTES - 4))), pc1 = (pc + 1) & 0x7FFF, v;
        if (insn & 0x80000000u) {                    /* a literal */
            dsp = (dsp + 1) & 31;
            ds[dsp] = t;
            t = insn & 0x7FFFFFFF;
            pc = pc1;
            k++;
            continue;
        }
        uint32_t kind = insn >> 29;
        if (kind == 0) {
            pc = insn & 0x7FFF;
            k++;
            continue;
        }
        if (kind == 1) {
            pc = t == 0 ? insn & 0x7FFF : pc1;
            t = ds[dsp];
            dsp = (dsp - 1) & 31;
            k++;
            continue;
        }
        if (kind == 2) {
            rsp = (rsp + 1) & 31;
            rs[rsp] = pc1 << 2;
            pc = insn & 0x7FFF;
            k++;
            continue;
        }
        if ((insn & F_BITS) || ((insn & 0x00100000u) && (t & HF32_IO_BASE)))
            goto slow;
        uint32_t n = ds[dsp], r = rs[rsp];
        switch ((insn >> 22) & 63) {
        case 0:  v = t; break;
        case 1:  v = n; break;
        case 2:  v = n + t; break;
        case 3:  v = n & t; break;
        case 4:  v = n | t; break;
        case 5:  v = n ^ t; break;
        case 6:  v = ~t; break;
        case 7:  v = n == t ? M32 : 0; break;
        case 8:  v = (int32_t)n < (int32_t)t ? M32 : 0; break;
        case 9:  v = n < t ? M32 : 0; break;
        case 10: v = t > 31 ? 0 : n >> t; break;
        case 11: v = t > 31 ? 0 : n << t; break;
        case 12: v = r; break;
        case 13:
            if (t & HF32_IO_BASE)
                goto slow;
            v = ld32(mem + (t & (HF32_RAM_BYTES - 4)));
            break;
        case 14:
            if (t & HF32_IO_BASE)
                goto slow;
            v = mem[t & (HF32_RAM_BYTES - 1)];
            break;
        case 15: v = dsp; break;
        case 16: v = n - t; break;
        case 17: v = t + 1; break;
        case 18: v = t - 1; break;
        case 19: v = t == 0 ? M32 : 0; break;
        case 20: v = (t & 0x80000000u) ? M32 : 0; break;
        case 21: v = n * t; break;
        case 22: v = (t >> 1) | (t & 0x80000000u); break;
        case 23: v = 0u - t; break;
        case 24: v = (uint32_t)(((uint64_t)n * t) >> 32); break;
        case 25: v = t > 31 ? ((n >> 31) ? M32 : 0) : (uint32_t)((int32_t)n >> t); break;
        default: goto slow;
        }
        if (insn & 0x00100000u) {
            if (insn & 0x00080000u)
                mem[t & (HF32_RAM_BYTES - 1)] = (uint8_t)n;
            else
                st32(mem + (t & (HF32_RAM_BYTES - 4)), n);
        }
        int32_t dd = (int32_t)(insn << 15) >> 30, rd = (int32_t)(insn << 13) >> 30;    /* two bits, signed: DELTAS */
        dsp = (dsp + (uint32_t)dd) & 31;
        rsp = (rsp + (uint32_t)rd) & 31;
        if ((insn & 0x00200000u) || dd == 1)
            ds[dsp] = t;
        if (rd == 1)
            rs[rsp] = t;
        pc = (insn & 0x10000000u) ? (r >> 2) & 0x7FFF : pc1;
        t = v;
        k++;
        continue;

    slow:
        m->pc = pc; m->t = t; m->dsp = dsp; m->rsp = rsp;
        m->steps += k - synced;
#ifndef HF32_MS_NOW
        m->ms_count += k - synced;
        m->ms += m->ms_count / 100;
        m->ms_count %= 100;
#endif
        hf32_step(m);
        synced = ++k;
        if (t & HF32_IO_BASE)
            return k;
        pc = m->pc; t = m->t; dsp = m->dsp; rsp = m->rsp;
    }
    m->pc = pc; m->t = t; m->dsp = dsp; m->rsp = rsp;
    m->steps += k - synced;
#ifndef HF32_MS_NOW
    m->ms_count += k - synced;
    m->ms += m->ms_count / 100;
    m->ms_count %= 100;
#endif
    return k;
}
