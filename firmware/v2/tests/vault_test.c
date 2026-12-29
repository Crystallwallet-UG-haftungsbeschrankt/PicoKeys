// SPDX-License-Identifier: AGPL-3.0-only
// Host-only NOR flash simulator. No device I/O, no persistent test credentials.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "vault_crypto.h"
#include <assert.h>
#include <stdio.h>

static uint8_t flash[2][PK_BANK_SIZE], backup[2][PK_BANK_SIZE];
static unsigned cut, ops;
static size_t tear_bytes = 4096;
static bool cancel, failed_rng;
static uint8_t board;

bool pk_poll(void) { return !cancel; }

void pk_device_id(uint8_t id[8]) {
    for (unsigned i = 0; i < 8; ++i) id[i] = (uint8_t)(board + i);
}

bool pk_random(uint8_t *out, size_t n) {
    // Test fixture only. Distinct test bytes across calls and simulated reboots.
    static uint32_t sequence;
    if (failed_rng) return false;
    while (n) {
        uint8_t buf[32];
        ++sequence;
        if (!pk_sha256(&sequence, sizeof(sequence), buf)) return false;
        size_t k = n < sizeof(buf) ? n : sizeof(buf);
        memcpy(out, buf, k);
        n -= k;
        out += k;
    }
    return true;
}

void pk_read(unsigned bank, size_t off, void *out, size_t n) {
    assert(bank < 2 && off <= PK_BANK_SIZE && n <= PK_BANK_SIZE - off);
    memcpy(out, flash[bank] + off, n);
}

bool pk_write(unsigned bank, size_t off, const void *data, size_t n) {
    assert(bank < 2 && off % 256 == 0 && n == 256 && off + n <= PK_BANK_SIZE);
    bool interrupted = ++ops == cut;
    for (size_t i = 0; i < n; ++i) assert(flash[bank][off + i] == 0xff);
    memcpy(flash[bank] + off, data, interrupted ? n / 2 : n);
    return !interrupted;
}

bool pk_erase(unsigned bank) {
    assert(bank < 2);
    bool interrupted = ++ops == cut;
    memset(flash[bank], 0xff, interrupted ? tear_bytes : PK_BANK_SIZE);
    return !interrupted;
}

static void interrupt_on(unsigned op) { ops = 0; cut = op; }
static void save(void) { memcpy(backup, flash, sizeof(backup)); }
static void restore(void) {
    memcpy(flash, backup, sizeof(flash));
    interrupt_on(0);
    assert(vault_init() && !vault_unlocked() && vault_get(0) == NULL);
}

static bool contains(const uint8_t *v, size_t n) {
    for (unsigned b = 0; b < 2; ++b)
        for (size_t i = 0; i <= PK_BANK_SIZE - n; ++i)
            if (!memcmp(flash[b] + i, v, n)) return true;
    return false;
}

static uint8_t pin[16], other[16];
static pk_credential example;

static void check_ec(void) {
    uint8_t a[32], b[32], ap[64], bp[64], x[32], y[32], der[80];
    size_t n = 0;
    assert(pk_keypair(a, ap) && pk_keypair(b, bp));
    assert(!pk_equal(a, b, 32) && !pk_equal(ap, bp, 64));
    assert(pk_ecdh(a, bp, x) && pk_ecdh(b, ap, y) && pk_equal(x, y, 32));
    assert(!pk_ecdh(a, (uint8_t[64]){0}, x) && pk_equal(x, (uint8_t[32]){0}, 32));
    assert(!pk_ecdh((uint8_t[32]){0}, ap, y) && pk_equal(y, (uint8_t[32]){0}, 32));
    assert(pk_sign(a, x, der, &n) && n <= 72 && n >= 8 && der[0] == 0x30);
    assert(!pk_sign((uint8_t[32]){0}, x, der, &n) && !n && pk_equal(der, (uint8_t[80]){0}, 80));
    failed_rng = true;
    assert(!pk_keypair(b, bp) && pk_equal(b, (uint8_t[32]){0}, 32));
    assert(pk_equal(bp, (uint8_t[64]){0}, 64));
    failed_rng = false;
}

static void check_kdf(void) {
    // Python hashlib.pbkdf2_hmac('sha256', bytes(range(16)), b'PicoKeys 2 KEK'
    //     + bytes(range(8)) + bytes(range(16, 32)), 32768, 32).
    static const uint8_t expected[32] = {
        0x0f,0x12,0x25,0xeb,0x80,0x03,0xfd,0x99,0x16,0x30,0x35,0xe3,0xd3,0xe8,0x0b,0x08,
        0x19,0xa4,0xbb,0x02,0x3a,0xe3,0xb6,0x98,0xeb,0x05,0x7d,0xba,0xc5,0x0d,0xe7,0xcb
    };
    uint8_t result[32];
    for (unsigned i = 0; i < 16; ++i) {
        pin[i] = (uint8_t)i;
        other[i] = (uint8_t)(i + 16);
    }
    assert(derive_kek(pin, other, result) == 0 && pk_equal(result, expected, 32));
    cancel = true;
    assert(derive_kek(pin, other, result) == 0x2d);
    assert(pk_equal(result, (uint8_t[32]){0}, 32));
    cancel = false;
}

static void initial_setup(void) {
    memset(flash, 0xff, sizeof(flash));
    assert(vault_init() && vault_ready() && !vault_has_pin());
    assert(vault_unlock(pin) == 0x35 && !vault_unlocked());
    save();
    failed_rng = true;
    assert(!vault_set_pin(pin) && !vault_unlocked());
    failed_rng = false;
    interrupt_on(0);
    assert(vault_set_pin(pin) && !vault_unlocked() && vault_has_pin());
    unsigned pages = ops;
    const unsigned cuts[] = {1, pages / 2, pages - 1, pages};
    for (size_t i = 0; i < sizeof(cuts) / sizeof(*cuts); ++i) {
        restore();
        interrupt_on(cuts[i]);
        assert(!vault_set_pin(pin) && !vault_unlocked());
        assert(!vault_init() && !vault_ready() && !vault_set_pin(other));
        interrupt_on(0);
        assert(vault_reset() && vault_ready() && !vault_has_pin());
    }
    assert(vault_set_pin(pin) && vault_init());
    assert(!vault_set_pin(other) && !vault_put(&example));
    assert(vault_unlock(pin) == 0 && vault_count() == 0);
    memcpy(example.rp_id, "keys.example", sizeof("keys.example"));
    memcpy(example.name, "example-user", sizeof("example-user"));
    memcpy(example.display, "Test display", sizeof("Test display"));
    assert(pk_sha256(example.rp_id, strlen(example.rp_id), example.rp_hash));
    assert(pk_random(example.id, sizeof(example.id)));
    example.user_len = 32;
    assert(pk_random(example.user_id, example.user_len));
    assert(pk_keypair(example.priv, example.pub));
    assert(vault_put(&example) && vault_count() == 1);
    const pk_credential *held = vault_get(0);
    assert(held && !memcmp(held, &example, sizeof(example)));
    vault_lock();
    assert(!memcmp(held, &(pk_credential){0}, sizeof(example)));
    assert(!vault_get(0) && !vault_count() && !vault_delete(0));
    assert(vault_init() && vault_probe(example.rp_hash, example.id));
    assert(!vault_probe(example.rp_hash, (uint8_t[PK_ID_LEN]){0}));
    assert(!contains(pin, sizeof(pin)) && !contains(example.priv, sizeof(example.priv)));
    assert(!contains(example.user_id, example.user_len) && !contains(example.id, sizeof(example.id)));
    assert(!contains((const uint8_t *)example.rp_id, strlen(example.rp_id)));
    save();
}

static void retry_log(void) {
    restore();
    cancel = true;
    assert(vault_unlock(pin) == 0x2d && vault_retries() == 8);
    cancel = false;
    board = 1;
    assert(vault_unlock(pin) == 0x31 && !vault_unlocked());
    board = 0;
    assert(vault_init() && vault_retries() == 7);
    for (unsigned i = 0; i < 24; ++i) {
        assert(vault_unlock(pin) == 0);
        assert(vault_init() && vault_retries() == 8 && !vault_unlocked());
    }
    for (unsigned i = 0; i < 8; ++i) {
        assert(vault_unlock(other) == (i == 7 ? 0x32 : 0x31));
        assert(vault_init() && vault_retries() == 7 - i);
        assert(!vault_unlocked() && !vault_get(0));
    }
    assert(vault_unlock(pin) == 0x32 && !vault_set_pin(other));
    for (unsigned i = 1; i <= 2; ++i) {
        restore();
        interrupt_on(i); // torn charge or torn successful verification
        assert(vault_unlock(pin) == 0x7f && !vault_unlocked());
        assert(vault_init() && vault_retries() == 7);
        assert(vault_unlock(pin) == 0 && vault_retries() == 8);
    }
}

static void interrupted_transactions(void) {
    restore();
    assert(vault_unlock(pin) == 0);
    cancel = true;
    assert(!vault_delete(0));
    cancel = false;
    assert(vault_ready() && !vault_unlocked() && vault_unlock(pin) == 0 && vault_count() == 1);
    unsigned old = flash[0][0] == 0xff ? 1u : 0u;
    interrupt_on(0);
    assert(vault_delete(0));
    unsigned writes = ops;
    // First, middle, last data page, commit page, then retiring the old bank.
    const unsigned cuts[] = {1, writes / 2, writes - 2, writes - 1, writes};
    for (size_t i = 0; i < sizeof(cuts) / sizeof(*cuts); ++i) {
        bool new_commit = cuts[i] == writes;
        tear_bytes = 1;
        restore();
        assert(vault_unlock(pin) == 0);
        interrupt_on(cuts[i]);
        assert(!vault_delete(0) && !vault_unlocked());
        assert(vault_init() && vault_unlock(pin) == 0);
        assert(vault_count() == (new_commit ? 0u : 1u));
        unsigned retired = new_commit ? old : (old ^ 1u);
        for (size_t off = 0; off < PK_BANK_SIZE; ++off) assert(flash[retired][off] == 0xff);
        restore();
        assert(vault_unlock(pin) == 0);
        interrupt_on(cuts[i]);
        assert(!vault_set_pin(other) && !vault_unlocked());
        assert(vault_init());
        assert(vault_unlock(new_commit ? pin : other) == 0x31);
        assert(vault_unlock(new_commit ? other : pin) == 0);
        assert(vault_count() == 1 && pk_equal(vault_get(0)->priv, example.priv, 32));
    }
    // Both commits survived. Refuse to revive stale records upon damage to
    // the newer snapshot, even if the previous snapshot still verifies.
    restore();
    assert(vault_unlock(pin) == 0);
    tear_bytes = 0;
    interrupt_on(writes);
    assert(!vault_delete(0) && !vault_unlocked());
    assert(vault_init());
    flash[old ^ 1u][4096] ^= 1;
    assert(!vault_init() && !vault_ready());
    tear_bytes = 4096;
    for (unsigned i = 1; i <= 2; ++i) {
        restore();
        assert(vault_unlock(pin) == 0);
        interrupt_on(i);
        assert(!vault_reset() && !vault_unlocked());
        if (vault_init()) assert(vault_has_pin() && vault_unlock(pin) == 0);
        else assert(!vault_ready() && !vault_unlocked());
        interrupt_on(0);
        assert(vault_reset() && !vault_has_pin());
    }
}

static void mutations(void) {
    restore();
    assert(vault_unlock(pin) == 0);
    pk_credential next = example;
    for (size_t i = 1; i < PK_MAX_CREDS; ++i) {
        assert(pk_random(next.id, sizeof(next.id)));
        assert(pk_random(next.user_id, next.user_len));
        assert(vault_put(&next));
    }
    assert(vault_count() == PK_MAX_CREDS);
    assert(pk_random(next.id, sizeof(next.id)) && vault_put(&next));
    assert(vault_count() == PK_MAX_CREDS && vault_get(PK_MAX_CREDS) == NULL);
    assert(pk_random(next.user_id, next.user_len) && !vault_put(&next));
    assert(pk_random(next.id, sizeof(next.id)) && !vault_put(&next));
    assert(vault_delete(0) && !vault_probe(example.rp_hash, example.id));
    assert(vault_set_pin(other) && !vault_unlocked() && vault_init());
    assert(vault_unlock(pin) == 0x31 && vault_unlock(other) == 0);
    assert(vault_count() == PK_MAX_CREDS - 1 && !vault_get(PK_MAX_CREDS - 1));
    assert(vault_reset() && !vault_unlocked() && !vault_has_pin());
    for (size_t i = 0; i < sizeof(flash); ++i) assert(((uint8_t *)flash)[i] == 0xff);
}

static void corrupt_store(void) {
    restore();
    unsigned bank = flash[0][0] == 0xff ? 1u : 0u;
    flash[bank][4096] ^= 1;
    assert(!vault_init() && !vault_ready() && !vault_set_pin(other));
    assert(vault_unlock(pin) == 0x7f && !vault_unlocked());
    // Even a well-formed outer checksum cannot authorize modified ciphertext.
    assert(pk_sha256(flash[bank], 20736, flash[bank] + PK_BANK_SIZE - 256));
    assert(vault_init() && vault_unlock(pin) == 0x7f && !vault_unlocked());
    assert(!vault_get(0) && !vault_ready() && vault_reset());
}

int main(void) {
    check_ec();
    check_kdf();
    initial_setup();
    retry_log();
    interrupted_transactions();
    mutations();
    corrupt_store();
    puts("OK: P-256, PIN KDF, encrypted storage, retry journal, interrupted writes, capacity and reset");
    return 0;
}
