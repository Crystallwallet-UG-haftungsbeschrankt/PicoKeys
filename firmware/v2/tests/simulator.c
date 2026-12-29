// SPDX-License-Identifier: AGPL-3.0-only
// Host simulator. Uses process pipes, a temporary NOR image and a virtual clock.
// No USB access. This file must never be linked into the hardware build.
#if defined(PICO_ON_DEVICE) || defined(NDEBUG)
#error "Host test with assertions required"
#endif
#include "pk.h"
#include "hid.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#endif

static uint8_t flash[2][PK_BANK_SIZE];
static uint32_t now;
static bool touch;

bool pk_random(uint8_t *out, size_t n) {
#ifdef _WIN32
    return BCryptGenRandom(NULL, out, (ULONG)n, BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f) return false;
    bool ok = fread(out, 1, n, f) == n;
    fclose(f);
    return ok;
#endif
}
uint32_t pk_now(void) { return now; }
bool pk_poll(void) { return true; }
uint8_t pk_presence(void) {
    if (!touch) return 0x2f;
    touch = false;
    return 0;
}
void pk_device_id(uint8_t id[8]) { memcpy(id, "HOSTTEST", 8); }
void pk_read(unsigned b, size_t off, void *out, size_t n) {
    assert(b < 2 && off <= PK_BANK_SIZE && n <= PK_BANK_SIZE-off);
    memcpy(out, flash[b]+off, n);
}
bool pk_erase(unsigned b) {
    assert(b < 2);
    memset(flash[b], 0xff, PK_BANK_SIZE);
    return true;
}
bool pk_write(unsigned b, size_t off, const void *buf, size_t n) {
    assert(b < 2 && n == 256 && off % 256 == 0 && off <= PK_BANK_SIZE-n);
    for (size_t i=0; i<n; ++i) flash[b][off+i] &= ((const uint8_t *)buf)[i];
    return true;
}

static void packet(const char *line) {
    uint8_t frame[PK_HID_FRAME];
    assert(strcspn(line, "\r\n") == sizeof frame * 2);
    for (size_t i=0; i<sizeof frame; ++i) {
        unsigned byte;
        assert(sscanf(line+2*i, "%2x", &byte) == 1);
        frame[i] = (uint8_t)byte;
    }
    pk_hid_receive(frame, sizeof frame, now);
    pk_hid_poll(now, false);
    pk_hid_process(now);
    while (pk_hid_peek(frame)) {
        for (size_t i=0; i<sizeof frame; ++i) printf("%02x", (unsigned)frame[i]);
        putchar('\n');
        pk_hid_sent(now);
    }
}

int main(void) {
    FILE *f = fopen("test.nor", "rb");
    if (f) {
        assert(fread(flash, sizeof flash, 1, f) == 1);
        fclose(f);
    } else memset(flash, 0xff, sizeof flash);
    assert(vault_init());
    char line[160];
    while (fgets(line, sizeof line, stdin)) {
        if (line[0] == '+') {
            now += (uint32_t)strtoul(line+1, NULL, 10);
            pk_pin_tick();
        } else if (line[0] == '!') {
            assert(!touch);
            touch = true;
        } else if (line[0] == '#') {
            f = fopen("test.nor", "wb");
            assert(f && fwrite(flash, sizeof flash, 1, f) == 1 && !fclose(f));
        } else if (line[0] == '?') {
            assert(!touch); // each simulated gesture must be used exactly once
        } else if (line[0] == '-') {
            assert(!vault_unlocked() && !vault_count());
        } else packet(line);
        puts(".");
        fflush(stdout);
    }
    pk_ctap_clear();
    return 0;
}
