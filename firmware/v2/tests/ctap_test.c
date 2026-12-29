// SPDX-License-Identifier: AGPL-3.0-only
// Host-only command boundary tests. Link with ctap.c and cbor.c alone.
// The fake board and synthetic credentials here are never linked to the device.
#include "pk.h"
#include "cbor.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); } } while (0)

enum { BAD_PARAM = 2, BAD_LENGTH = 3, BAD_TYPE = 0x11, BAD_CBOR = 0x12, MISSING = 0x14,
       LIMIT = 0x15, UNSUPPORTED = 0x2b, OPTION = 0x2c, CANCEL = 0x2d, NO_CREDS = 0x2e,
       NOT_ALLOWED = 0x30, AUTH = 0x33, PIN_REQUIRED = 0x36, INTERNAL = 0x7f };
static bool healthy = true, unlocked, scoped, cancelled;
static uint8_t presence, rp[32] = { 'a' }, hash[32] = { 7 }, proof[32] = { 9 };
static uint32_t now, cid = 1;
static unsigned touches, resets, signs, writes, pin_calls;
static pk_credential records[3];

uint32_t pk_channel(void) { return cid; }
uint32_t pk_now(void) { return now; }
uint8_t pk_presence(void) { ++touches; return presence; }
bool pk_poll(void) { return !cancelled; }
void pk_pin_tick(void) { pk_ctap_tick(); }
void pk_pin_clear(void) { unlocked = false; }
void pk_pin_used(void) { CHECK(unlocked); }
void pk_pin_finish(void) {}
uint8_t pk_pin_command(const uint8_t *in, size_t n, uint8_t *out, size_t *len) {
    (void)in; (void)n; (void)out; (void)len;
    ++pin_calls;
    return MISSING;
}

uint8_t pk_pin_auth(int version, const uint8_t *auth, size_t n, const uint8_t *msg,
                    size_t size, int permission, const uint8_t *bound, bool bind) {
    if (!unlocked || version != 2 || n != 32 || memcmp(auth, proof, 32)) return AUTH;
    if (scoped && (!bound || memcmp(bound, rp, 32))) return AUTH;
    if (permission == PK_PERM_CM) {
        CHECK(!bind && size && msg[0] >= 1 && msg[0] <= 7);
        cb_val item;
        if (size > 1) CHECK(cb_parse(msg + 1, size - 1, &item));
    } else {
        CHECK((permission == PK_PERM_MC || permission == PK_PERM_GA) && bind && bound);
        CHECK(size == 32 && !memcmp(msg, hash, 32));
    }
    return 0;
}

bool vault_ready(void) { return healthy; }
bool vault_has_pin(void) { return healthy; }
bool vault_unlocked(void) { return unlocked; }
bool vault_reset(void) { ++resets; return true; }
size_t vault_count(void) { return unlocked ? 3 : 0; }
const pk_credential *vault_get(size_t i) { return i < vault_count() ? &records[i] : NULL; }
bool vault_probe(const uint8_t r[32], const uint8_t id[PK_ID_LEN]) {
    return !memcmp(r, rp, 32) && !memcmp(id, records[0].id, PK_ID_LEN);
}
bool vault_delete(size_t i) { (void)i; ++writes; return true; }
bool vault_put(const pk_credential *c) { (void)c; ++writes; return true; }
void pk_wipe(void *p, size_t n) { memset(p, 0, n); }
bool pk_equal(const void *p, const void *q, size_t n) { return !memcmp(p, q, n); }
// Deterministic markers for checking the command's inputs/outputs only.
bool pk_sha256(const void *data, size_t n, uint8_t out[32]) {
    memset(out, 0, 32);
    if (n) out[0] = *(const uint8_t *)data;
    return true;
}
bool pk_sign(const uint8_t sk[32], const uint8_t digest[32], uint8_t out[80], size_t *n) {
    CHECK(unlocked && digest[0] == 'a' && sk[0] != 0);
    ++signs;
    out[0] = 1; *n = 1;
    return true;
}
bool pk_keypair(uint8_t sk[32], uint8_t pk[64]) { (void)sk; (void)pk; return false; }
bool pk_random(uint8_t *out, size_t n) { (void)out; (void)n; return false; }

static uint8_t request[PK_MAX_MSG + 1], reply[PK_MAX_MSG + 2];
static cb_writer w;
static void start(uint8_t cmd) {
    request[0] = cmd;
    w = cb_init(request + 1, sizeof request - 1);
}
static cb_val run(uint8_t expected) {
    CHECK(w.ok);
    memset(reply, 0xcc, sizeof reply);
    size_t n = pk_ctap(request, w.len + 1, reply + 1);
    CHECK(n >= 1 && n <= PK_MAX_MSG && reply[1] == expected);
    CHECK(reply[0] == 0xcc && reply[PK_MAX_MSG + 1] == 0xcc);
    cb_val root = {0};
    if (expected) {
        CHECK(n == 1);
        for (size_t i = 2; i <= PK_MAX_MSG; ++i) CHECK(reply[i] == 0);
    } else if (n > 1) {
        CHECK(cb_parse(reply + 2, n - 1, &root) && root.type == CB_MAP);
    }
    return root;
}

#define RAW(status, cmd, ...) do { const uint8_t payload[] = {__VA_ARGS__}; \
    start(cmd); cb_raw(&w, payload, sizeof payload); run(status); } while (0)

static void malformed(void) {
    CHECK(pk_ctap(NULL, 0, reply) == 1 && reply[0] == BAD_LENGTH);
    start(4); w.len = PK_MAX_MSG; run(0x39);
    start(0xff); run(1);
    RAW(BAD_LENGTH, 4, 0xa0);
    RAW(BAD_LENGTH, 7, 0xa0);
    RAW(BAD_LENGTH, 8, 0xa0);
    RAW(BAD_LENGTH, 11, 0xa0);
    RAW(BAD_CBOR, 1, 0xa1, 1, 0x58, 0x20, 1);
    RAW(BAD_CBOR, 2, 0xa2, 1, 0x61, 'a', 1, 0x61, 'b');
    RAW(BAD_TYPE, 2, 0x80);
    RAW(MISSING, 2, 0xa0);
    RAW(BAD_TYPE, 2, 0xa2, 1, 0x41, 'a', 2, 0x40);
    RAW(BAD_LENGTH, 2, 0xa2, 1, 0x61, 'a', 2, 0x40);
    RAW(MISSING, 2, 0xa1, 6, 0x41, 1);
    RAW(BAD_PARAM, 2, 0xa2, 6, 0x41, 1, 7, 3);
    RAW(BAD_TYPE, 2, 0xa2, 6, 0x41, 1, 7, 0xf5);
    RAW(0x3e, 10, 0xa1, 1, 8);
    RAW(BAD_PARAM, 10, 0xa2, 1, 3, 2, 0xa0);
    RAW(PIN_REQUIRED, 10, 0xa1, 1, 1);
    CHECK(!touches && !signs && !writes && !resets);
    RAW(0x31, 1, 0xa1, 8, 0x40); // empty PIN parameter is a selection gesture
    CHECK(touches == 1);
}

static void descriptor(size_t index) {
    cb_map(&w, 2);
    cb_text(&w, "id"); cb_bytes(&w, records[index].id, PK_ID_LEN);
    cb_text(&w, "type"); cb_text(&w, "public-key");
}
static void registration(bool resident, int alg, size_t id_len) {
    static const uint8_t id[65] = {1};
    start(1); cb_map(&w, 7);
    cb_int(&w, 1); cb_bytes(&w, hash, 32);
    cb_int(&w, 2); cb_map(&w, 1);
    cb_text(&w, "id"); cb_text(&w, "a");
    cb_int(&w, 3); cb_map(&w, 1);
    cb_text(&w, "id"); cb_bytes(&w, id, id_len);
    cb_int(&w, 4); cb_array(&w, 1); cb_map(&w, 2);
    cb_text(&w, "alg"); cb_int(&w, alg);
    cb_text(&w, "type"); cb_text(&w, "public-key");
    cb_int(&w, 7); cb_map(&w, 1);
    cb_text(&w, "rk"); cb_bool(&w, resident);
    cb_int(&w, 8); cb_bytes(&w, proof, 32);
    cb_int(&w, 9); cb_int(&w, 2);
}
static void registrations(void) {
    unlocked = true;
    unsigned before = touches;
    registration(false, -7, 1); run(UNSUPPORTED);
    registration(true, -257, 1); run(0x26);
    registration(true, -7, 0); run(BAD_LENGTH);
    registration(true, -7, 65); run(BAD_LENGTH);
    CHECK(touches == before);
    presence = CANCEL; registration(true, -7, 64); run(CANCEL); presence = 0;
    // The test RNG fails. Registration must not persist a partial credential.
    registration(true, -7, 64); run(INTERNAL);
    CHECK(touches == before + 2 && !writes);
}
static void assertion(size_t count) {
    start(2); cb_map(&w, count);
    cb_int(&w, 1); cb_text(&w, "a");
    cb_int(&w, 2); cb_bytes(&w, hash, 32);
}
static void verified(void) {
    assertion(4);
    cb_int(&w, 6); cb_bytes(&w, proof, 32);
    cb_int(&w, 7); cb_int(&w, 2);
}
static void option(const char *name, bool value) {
    cb_int(&w, 5); cb_map(&w, 1); cb_text(&w, name); cb_bool(&w, value);
}
static void assertions(void) {
    assertion(2); run(PIN_REQUIRED);
    assertion(3); option("rk", false); run(UNSUPPORTED);
    assertion(3); option("uv", true); run(OPTION);
    assertion(3); cb_int(&w, 3); cb_array(&w, 33);
    for (int i = 0; i < 33; ++i) cb_int(&w, i);
    run(LIMIT);
    assertion(3); option("up", false); run(NO_CREDS);
    assertion(4); cb_int(&w, 3); cb_array(&w, 1); descriptor(0);
    option("up", false);
    cb_val probe = run(0);
    CHECK(!cb_get(probe, 4).type && cb_get(probe, 2).p[32] == 0);
    verified(); run(AUTH);
    CHECK(!signs && touches == 1);
    unlocked = true;
    presence = CANCEL; verified(); run(CANCEL);
    presence = 0; cancelled = true; verified(); run(CANCEL);
    cancelled = false;
    start(8); run(NOT_ALLOWED);
    CHECK(!signs);
    verified(); CHECK(cb_get(run(0), 5).i == 2);
    start(8); CHECK(!cb_get(run(0), 5).type);
    start(8); run(NOT_ALLOWED);
    CHECK(signs == 2);
    verified(); run(0); ++cid; start(8); run(NOT_ALLOWED);
    verified(); run(0); start(4); run(0); start(8); run(NOT_ALLOWED);
    verified(); run(0); unlocked = false; start(8); run(NOT_ALLOWED);
    unlocked = true;
}

static void cm(int sub, unsigned index) {
    start(10); cb_map(&w, sub < 3 ? 3 : 4);
    cb_int(&w, 1); cb_int(&w, sub);
    if (sub >= 3) {
        cb_int(&w, 2); cb_map(&w, 1);
        if (sub == 4) {
            cb_int(&w, 1); cb_bytes(&w, records[index].rp_hash, 32);
        } else {
            cb_int(&w, 2); descriptor(index);
        }
    }
    cb_int(&w, 3); cb_int(&w, 2);
    cb_int(&w, 4); cb_bytes(&w, proof, 32);
}
static void management(void) {
    scoped = true;
    cm(1, 0); run(AUTH);
    cm(2, 0); run(AUTH);
    cm(4, 2); run(AUTH);
    cm(6, 2); run(AUTH);
    cm(7, 2); run(AUTH);
    cm(4, 0); CHECK(cb_get(run(0), 9).i == 2);
    RAW(0, 10, 0xa1, 1, 5);
    RAW(NOT_ALLOWED, 10, 0xa1, 1, 5);
    cm(4, 0); run(0);
    RAW(NOT_ALLOWED, 10, 0xa1, 1, 3);
    RAW(NOT_ALLOWED, 10, 0xa1, 1, 5);
    presence = CANCEL; cm(6, 0); run(CANCEL); presence = 0;
    CHECK(!writes);
    scoped = false;
    cm(2, 0); CHECK(cb_get(run(0), 5).i == 2);
    ++cid;
    RAW(NOT_ALLOWED, 10, 0xa1, 1, 3);
}

static void recovery(void) {
    healthy = false;
    start(4); CHECK(cb_get(run(0), 3).n == 16);
    start(6); run(INTERNAL);
    start(11); run(INTERNAL);
    CHECK(!pin_calls);
    presence = CANCEL; start(7); run(CANCEL); presence = 0;
    CHECK(!resets);
    now = 9999; start(7); run(0);
    CHECK(resets == 1 && !unlocked);
    healthy = true;
    start(7); run(NOT_ALLOWED);
    unlocked = true;
    verified(); run(0); now += 30000;
    start(8); run(NOT_ALLOWED);
    cm(2, 0); run(0); now += 30000;
    RAW(NOT_ALLOWED, 10, 0xa1, 1, 3);
    now = 1; pk_ctap_clear(); start(7); run(NOT_ALLOWED);
}

int main(void) {
    for (size_t i = 0; i < 3; ++i) {
        pk_credential *c = &records[i];
        c->rp_id[0] = i == 2 ? 'b' : 'a';
        c->rp_hash[0] = (uint8_t)c->rp_id[0];
        c->priv[0] = c->id[0] = c->user_id[0] = (uint8_t)(i + 1);
        c->user_len = 1;
    }
    malformed();
    assertions();
    registrations();
    management();
    recovery();
    puts("PASS: CTAP malformed requests, cancellation, scope, continuation, expiry, recovery");
    return 0;
}
