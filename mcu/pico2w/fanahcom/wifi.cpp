// FANAHCOM on the Raspberry Pi Pico 2 W, step 5: the same bytes as on USB over WiFi, one TCP connection on port
// WIFI_PORT. The radio stays off until a network is stored; the network and its password come over USB only (command
// 0x0C), go into the flash as they are, and the password is never sent back. Whoever is in that network can use the
// board: the connection itself has no password.
//
// The wireless driver and TCP/IP run on core 0 (their interrupts are core 0's), core 1's frames never wait for them.

#include "fanahcom.h"
#include <WiFi.h>
#include <SimpleMDNS.h>

#define WIFI_NAME   "fanahcom-pico"            // fanahcom-pico.local
#define WIFI_MAGIC  0x46495746u                // "FWIF"
#define RETRY_MS    8000u                      // no connection for so long: ask for it again

typedef struct {                               // a flash page, the CRC-32 last
    uint32_t magic, version;
    char ssid[33], password[64];
    uint8_t fill[FLASH_PAGE_SIZE - 8 - 33 - 64 - 4];
    uint32_t crc;
} stored_t;
static_assert(sizeof(stored_t) == FLASH_PAGE_SIZE, "one page");

enum { NO_NETWORK = 0, CONNECTING = 1, CONNECTED = 2, NOT_FOUND = 3, REFUSED = 4 };

static WiFiServer server(WIFI_PORT);
static WiFiClient client;
extern struct netif *__getCYW43Netif();        // the package's network interface

static bool open_, named, radio;
static uint32_t asked, looked, heard, polled;
static uint8_t trouble = CONNECTING;           // why there is no connection, as the last attempt said

static const stored_t *stored()
{
    const stored_t *s = (const stored_t *)flash_at(WIFI_FLASH);
    return s->magic == WIFI_MAGIC && s->version == 1 && s->crc == crc32((const uint8_t *)s, sizeof *s - 4) ? s : 0;
}

// Asks for the stored network; does not wait for the answer. The library's own begin waits for it with an open
// network or a wrong password, up to 15 s, and the watchdog would restart the board. So the library only starts the
// radio and the interface, asking for the network at a hardware address that nobody has, which returns at once; the
// driver's call then asks for the real one.
static void join()
{
    static const uint8_t nobody[6] = { 0x02, 0, 0, 0, 0, 0x01 };
    const stored_t *s = stored();
    asked = millis();
    if (!s)
        return;
    if (!radio) {
        WiFi.mode(WIFI_STA);
        WiFi.setHostname(WIFI_NAME);
        WiFi.beginNoBlock(s->ssid, "no password", nobody);
        radio = true;
    }
    cyw43_arch_wifi_connect_async(s->ssid, s->password[0] ? s->password : NULL,
                                  s->password[0] ? CYW43_AUTH_WPA2_AES_PSK : CYW43_AUTH_OPEN);
}

static bool connected()
{
    struct netif *n = radio ? __getCYW43Netif() : NULL;
    return n && netif_is_link_up(n) && !ip4_addr_isany_val(*netif_ip4_addr(n));
}

void wifi_close()
{
    if (!open_)
        return;
    open_ = false;
    client.stop(100);
    client = WiFiClient();
}

void wifi_setup() { join(); }

void wifi_loop(bool usb_busy)
{
    uint32_t t = millis();
    if (t - looked < 50)
        return;
    looked = t;
    if (open_ && !client.connected())
        wifi_close();
    if (!stored())
        return;
    if (connected()) {
        asked = t;
        trouble = CONNECTING;
        if (!named) {
            MDNS.begin(WIFI_NAME);
            server.begin();
            named = true;
        }
    } else {
        int link = cyw43_wifi_link_status(&cyw43_state, CYW43_ITF_STA);
        if (link == CYW43_LINK_NONET)
            trouble = NOT_FOUND;
        else if (link == CYW43_LINK_BADAUTH)
            trouble = REFUSED;
        if (t - asked > RETRY_MS)
            join();
    }
    if (named && server.hasClient()) {
        WiFiClient c = server.accept();
        if (usb_busy || (open_ && t - heard < BUSY_MS)) {      // the board has a PC already
            c.stop(100);
            return;
        }
        wifi_close();
        client = c;
        client.setNoDelay(true);
        client.keepAlive(5, 2, 3);                             // a PC that vanished: closed after some 11 s
        open_ = true;
        heard = t;
        port_opened();
    }
}

bool wifi_open() { return open_; }

uint32_t wifi_read(uint8_t *p, uint32_t most)
{
    // asking TCP takes as long as half a slice of Forth: once a millisecond, but without a pause while bytes come
    if (!open_ || micros() - polled < 1000)
        return 0;
    int n = client.available();
    if (n <= 0) {
        polled = micros();
        return 0;
    }
    n = client.read(p, (uint32_t)n < most ? (uint32_t)n : most);
    heard = millis();
    return n > 0 ? n : 0;
}

uint32_t wifi_room() { return open_ ? client.availableForWrite() : 0; }

// Never more than TCP takes at once, so nothing waits inside. A PC that takes nothing for 3 s has lost a part of the
// bytes: then the connection ends rather than going on with a hole.
void wifi_write(const uint8_t *p, uint32_t n)
{
    uint32_t last = millis();
    while (n && open_) {
        uint32_t k = client.connected() ? client.availableForWrite() : 0;
        if (k)
            k = client.write(p, n < k ? n : k);
        if (k) {
            p += k;
            n -= k;
            last = millis();
        } else if (!client.connected() || millis() - last > 3000) {
            wifi_close();
        } else {
            delay(1);
        }
    }
}

// ---- command 0x0C: 0 status | 1 set: SSID length 1, SSID, password | 2 forget; 1 and 2 only over USB ----

static void store(const uint8_t *ssid, uint32_t ns, const uint8_t *password, uint32_t np)
{
    static stored_t s;
    memset(&s, 0, sizeof s);
    s.magic = WIFI_MAGIC;
    s.version = 1;
    memcpy(s.ssid, ssid, ns);
    memcpy(s.password, password, np);
    s.crc = crc32((const uint8_t *)&s, sizeof s - 4);
    flash_erase(WIFI_FLASH);
    flash_page(WIFI_FLASH, (const uint8_t *)&s);
    memset(&s, 0, sizeof s);
}

uint32_t wifi_status(uint8_t *o)               // state 1, dBm 1 (signed), address 4, port 2, SSID; at most 40
{
    const stored_t *s = stored();
    bool up = s && connected();
    memset(o, 0, 8);
    o[0] = !s ? NO_NETWORK : up ? CONNECTED : trouble;
    if (up) {
        IPAddress a = WiFi.localIP();
        o[1] = (uint8_t)(int8_t)WiFi.RSSI();
        for (int k = 0; k < 4; k++)
            o[2 + k] = a[k];
    }
    o[6] = (uint8_t)WIFI_PORT;
    o[7] = (uint8_t)(WIFI_PORT >> 8);
    uint32_t n = s ? strlen(s->ssid) : 0;
    if (s)
        memcpy(o + 8, s->ssid, n);
    return 8 + n;
}

int wifi_set(const uint8_t *p, uint32_t n)     // SSID length 1, SSID, password
{
    if (n < 2 || p[0] < 1 || p[0] > 32 || n < 1u + p[0])
        return BAD_LENGTH;
    uint32_t np = n - 1 - p[0];
    if ((np && np < 8) || np > 63 || memchr(p + 1, 0, n - 1))
        return BAD_LENGTH;
    store(p + 1, p[0], p + 1 + p[0], np);
    trouble = CONNECTING;
    if (radio)
        cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
    join();
    return stored() ? OK : FLASH_FAILED;
}

int wifi_forget()
{
    if (*(const uint32_t *)flash_at(WIFI_FLASH) != 0xFFFFFFFFu)
        flash_erase(WIFI_FLASH);
    if (radio)
        WiFi.disconnect(true);
    radio = false;
    trouble = CONNECTING;
    return stored() ? FLASH_FAILED : OK;
}
