// SPDX-License-Identifier: AGPL-3.0-only
// Host-only transport test. Compile with hid.c, not the physical device.
#include "pk.h"
#include "button.h"
#include "hid.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); } } while (0)

enum { PING = 0x81, INIT = 0x86, WINK = 0x88, CBOR = 0x90, CANCEL = 0x91 };
static uint32_t now, a, b;
static unsigned calls, invalidations;
static uint8_t frame[64];
static const uint8_t nonce[] = {42, 75, 4, 17, 81, 44, 2, 15};

uint32_t pk_now(void) { return now; }
void pk_wipe(void *p, size_t n) { memset(p, 0, n); }
void pk_ctap_invalidate_sequence(void) { ++invalidations; }

static void send(uint32_t cid, uint8_t cmd, size_t total, const uint8_t *data) {
    uint8_t packet[64];
    memset(packet, 0xe7, sizeof packet); // padding must never be copied into responses
    packet[0] = (uint8_t)(cid >> 24);
    packet[1] = (uint8_t)(cid >> 16);
    packet[2] = (uint8_t)(cid >> 8);
    packet[3] = (uint8_t)cid;
    packet[4] = cmd;
    size_t off = cmd & 0x80 ? 7 : 5;
    if (off == 7) {
        packet[5] = (uint8_t)(total >> 8);
        packet[6] = (uint8_t)total;
    }
    if (data) memcpy(packet + off, data, total < 64 - off ? total : 64 - off);
    pk_hid_receive(packet, sizeof packet, now);
}

static uint32_t unpack(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void take(uint32_t cid, uint8_t cmd, size_t size) {
    CHECK(pk_hid_peek(frame));
    uint8_t retry[64];
    CHECK(pk_hid_peek(retry) && !memcmp(retry, frame, 64));
    CHECK(unpack(frame) == cid && frame[4] == cmd);
    size_t off = 5;
    if (cmd & 0x80) {
        CHECK(((size_t)frame[5] << 8 | frame[6]) == size);
        off = 7;
    }
    for (size_t i = size + off; i < 64; ++i) CHECK(frame[i] == 0);
    pk_hid_sent(now);
}

static void expect_error(uint32_t cid, unsigned code) {
    take(cid, 0xbf, 1);
    CHECK(frame[7] == code);
}

static uint32_t allocate(void) {
    send(UINT32_MAX, INIT, 8, nonce);
    take(UINT32_MAX, INIT, 17);
    CHECK(!memcmp(frame + 7, nonce, 8) && frame[19] == 2 && frame[23] == 0x0d);
    uint32_t cid = unpack(frame + 15);
    CHECK(cid != 0 && cid != UINT32_MAX);
    return cid;
}

enum { ECHO, DO_CANCEL, DO_RESYNC, DO_DISCONNECT, TOO_BIG };
static int action;

size_t pk_ctap(const uint8_t *request, size_t len, uint8_t *response) {
    CHECK(len > 0 && len <= PK_MAX_MSG && pk_channel() == a);
    ++calls;
    if (action == DO_CANCEL) {
        CHECK(pk_hid_poll(now, false));
        take(a, 0xbb, 1);
        CHECK(frame[7] == 1);
        CHECK(pk_hid_poll(now + 20u, false) && !pk_hid_peek(frame));
        now += 80u;
        CHECK(pk_hid_poll(now, false));
        take(a, 0xbb, 1);
        CHECK(frame[7] == 1);
        CHECK(pk_hid_poll(now, true));
        take(a, 0xbb, 1);
        CHECK(frame[7] == 2);
        send(b, PING, 0, NULL);
        expect_error(b, 6);
        send(b, CANCEL, 0, NULL);
        CHECK(pk_hid_poll(now, true) && !pk_hid_peek(frame));
        send(a, CANCEL, 0, NULL);
        CHECK(!pk_hid_poll(now, true) && !pk_hid_peek(frame));
    } else if (action == DO_RESYNC) {
        send(a, INIT, 8, nonce);
        pk_hid_process(now); // cannot re-enter dispatch
        CHECK(!pk_hid_poll(now, false));
        CHECK(request[0] == 0x66 && !pk_hid_peek(frame));
    } else if (action == DO_DISCONNECT) {
        pk_hid_reset();
        CHECK(!pk_hid_poll(now, false) && request[0] == 0x66);
    } else if (action == TOO_BIG) {
        return PK_MAX_MSG + 1;
    }
    memcpy(response, request, len);
    return len;
}

static void echo(uint8_t cmd, size_t n) {
    static uint8_t body[PK_HID_LIMIT];
    for (size_t i = 0; i < n; ++i) body[i] = (uint8_t)(i * 13 + 19);
    send(a, cmd, n, body);
    for (size_t off = 57, seq = 0; off < n; off += 59) {
        CHECK(!pk_hid_peek(frame));
        send(a, (uint8_t)seq++, n - off, body + off);
    }
    pk_hid_process(now);
    take(a, cmd, n);
    CHECK(!memcmp(frame + 7, body, n < 57 ? n : 57));
    for (size_t off = 57, seq = 0; off < n; off += 59) {
        if (off == 57) {
            send(b, PING, 0, NULL);
            expect_error(b, 6);
        }
        take(a, (uint8_t)seq++, n - off);
        CHECK(!memcmp(frame + 5, body + off, n - off < 59 ? n - off : 59));
    }
    CHECK(pk_hid_idle() && !pk_hid_peek(frame));
}

static void test_led(void) {
    pk_led led = {0};
    CHECK(pk_led_level(&led, 0, false, false));
    CHECK(pk_led_level(&led, 4321, false, false));
    CHECK(!pk_led_level(&led, 4321, false, true));
    CHECK(!pk_led_level(&led, 4385, false, true));
    CHECK(pk_led_level(&led, 4386, false, true));
    CHECK(!pk_led_level(&led, 4451, false, true));
    CHECK(!pk_led_level(&led, 4500, true, true));
    CHECK(!pk_led_level(&led, 4679, true, false));
    CHECK(pk_led_level(&led, 4680, true, false));
    CHECK(!pk_led_level(&led, 4860, true, false));
    CHECK(pk_led_level(&led, 4861, false, false));
    CHECK(!pk_led_level(&led, UINT32_MAX-90u, true, false));
    CHECK(!pk_led_level(&led, 88, true, false));
    CHECK(pk_led_level(&led, 89, true, false));
}

static void test_switch(void) {
    pk_button k = {0};
    for (uint32_t t = 0; t < 1000; ++t) CHECK(!pk_button_sample(&k, true, t));
    CHECK(!pk_button_sample(&k, false, 1100));
    CHECK(!pk_button_sample(&k, false, 1120));
    CHECK(!pk_button_sample(&k, true, 1200));
    CHECK(!pk_button_sample(&k, false, 1218)); // bounce
    CHECK(!pk_button_sample(&k, true, 1220));
    CHECK(!pk_button_sample(&k, true, 1240));
    CHECK(!pk_button_sample(&k, false, 1270));
    CHECK(!pk_button_sample(&k, false, 1289));
    CHECK(pk_button_sample(&k, false, 1290));
    CHECK(!pk_button_sample(&k, false, 1450));
    CHECK(!pk_button_sample(&k, true, UINT32_MAX - 10));
    CHECK(!pk_button_sample(&k, true, 10));
    CHECK(!pk_button_sample(&k, false, 20));
    CHECK(pk_button_sample(&k, false, 40));
}

int main(void) {
    pk_hid_reset();
    pk_hid_receive(NULL, 64, now);
    pk_hid_receive(frame, 63, now);
    send(0, INIT, 8, nonce);
    expect_error(0, 11);
    send(UINT32_MAX, INIT, 7, nonce);
    expect_error(UINT32_MAX, 3);
    send(UINT32_MAX, PING, 0, NULL);
    expect_error(UINT32_MAX, 11);
    a = allocate();
    b = allocate();
    CHECK(a != b);
    send(a, CANCEL, 0, NULL);
    send(a, 0, 0, NULL);
    CHECK(!pk_hid_peek(frame));
    send(a, 0x83, 0, NULL);
    expect_error(a, 1);
    send(a, CBOR, 0, NULL);
    expect_error(a, 3);
    send(a, CBOR, PK_MAX_MSG + 1, NULL);
    expect_error(a, 3);
    send(a, PING, PK_HID_LIMIT + 1, NULL);
    expect_error(a, 3);

    send(a, PING, 58, NULL);
    send(b, PING, 0, NULL);
    expect_error(b, 6);
    send(a, 1, 0, NULL);
    expect_error(a, 4);
    CHECK(pk_hid_idle());
    now = UINT32_MAX - 100u;
    send(a, PING, 120, NULL);
    now += 499u;
    CHECK(pk_hid_poll(now, false) && !pk_hid_peek(frame));
    CHECK(pk_hid_poll(++now, false));
    expect_error(a, 5);
    CHECK(pk_hid_idle());
    send(a, PING, 500, NULL);
    send(a, INIT, 8, nonce);
    take(a, INIT, 17);
    CHECK(unpack(frame + 15) == a);
    send(a, WINK, 0, NULL);
    pk_hid_process(now);
    take(a, WINK, 0);
    CHECK(pk_hid_winking(now) && !pk_hid_winking(now + 1000u));
    size_t sizes[] = {0, 1, 56, 57, 58, 115, 116, 117, 2048, PK_HID_LIMIT};
    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; ++i) echo(PING, sizes[i]);
    echo(CBOR, PK_MAX_MSG);
    CHECK(calls == 1 && invalidations);
    unsigned prev = invalidations;
    send(b, PING, 0, NULL);
    pk_hid_process(now);
    CHECK(invalidations == prev + 1);
    take(b, PING, 0);
    send(a, PING, 58, NULL);
    send(a, 0, 1, nonce);
    pk_hid_process(now);
    take(a, PING, 58);
    now += 1999u;
    CHECK(pk_hid_poll(now, false) && pk_hid_peek(frame) && !pk_hid_idle());
    CHECK(pk_hid_poll(++now, false) && !pk_hid_peek(frame) && pk_hid_idle());
    send(a, CBOR, 1, nonce);
    send(a, CANCEL, 0, NULL);
    pk_hid_process(now);
    take(a, CBOR, 1);
    CHECK(frame[7] == 0x2d && calls == 1);
    uint8_t request = 0x66;
    action = DO_CANCEL;
    send(a, CBOR, 1, &request);
    pk_hid_process(now);
    take(a, CBOR, 1);
    CHECK(frame[7] == 0x2d && !pk_hid_peek(frame));
    action = DO_RESYNC;
    send(a, CBOR, 1, &request);
    pk_hid_process(now);
    take(a, INIT, 17);
    CHECK(unpack(frame + 15) == a && !memcmp(frame + 7, nonce, 8));
    CHECK(!pk_hid_peek(frame));
    action = TOO_BIG;
    send(a, CBOR, 1, &request);
    pk_hid_process(now);
    take(a, CBOR, 1);
    CHECK(frame[7] == 0x7f);
    action = DO_DISCONNECT;
    send(a, CBOR, 1, &request);
    pk_hid_process(now);
    CHECK(pk_hid_idle() && !pk_hid_peek(frame));
    send(a, PING, 0, NULL);
    expect_error(a, 11);
    test_switch();
    test_led();
    puts("PASS: HID framing, arbitration, keepalive, cancellation, resync, disconnect, button cycles, LED");
    return 0;
}
