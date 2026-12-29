// SPDX-License-Identifier: AGPL-3.0-only
// PicoKeys v2 encrypted credential store. Single writer, two alternating banks.
#include "vault_crypto.h"

enum { PAGE = 256, RETRIES = 8, NO_BANK = 2 };

// The disk format uses byte fields only. All multi-byte integers are little endian.
// The hash in the commit page detects torn writes. Authentication of the payload,
// public probe index and generation takes place with AES-GCM after PIN entry.
typedef struct {
    uint8_t count;
    pk_credential records[PK_MAX_CREDS];
} contents;

typedef struct {
    uint8_t magic[8], rounds[4], salt[16], nonce[12];
    uint8_t wrapped[32], tag[16];
} envelope;

typedef struct {
    envelope key;
    uint8_t generation[4], nonce[12], probes[PK_MAX_CREDS][32];
    uint8_t ciphertext[sizeof(contents)], tag[16];
} snapshot;

#define BODY_BYTES ((sizeof(snapshot) + PAGE - 1u) / PAGE * PAGE)
#define COMMIT_OFF (PK_BANK_SIZE - PAGE)
#define JOURNAL_PAIRS ((COMMIT_OFF - BODY_BYTES) / (2u * PAGE))
_Static_assert(sizeof(pk_credential) == 609, "Bump the vault format on record layout changes");
_Static_assert(PK_MAX_CREDS == 32 && PK_ID_LEN == 32, "Unexpected credential layout");
_Static_assert(sizeof(snapshot) == 20633, "Unexpected padding in snapshot");
_Static_assert(BODY_BYTES + 2 * RETRIES * PAGE <= COMMIT_OFF, "Insufficient retry journal");

static const uint8_t magic[8] = {'P','K','2','S','T','O','R',1};
static union {
    snapshot image;
    uint8_t pages[BODY_BYTES];
} disk;
static contents plain;
static uint8_t dek[32];
static unsigned active = NO_BANK, next_pair;
static uint8_t retries;
static bool ready, unlocked, cleanup_pending;

static uint32_t get32(const uint8_t p[4]) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put32(uint8_t p[4], uint32_t n) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(n >> (8u * i));
}

static bool filled(const uint8_t *p, size_t n, uint8_t value) {
    for (size_t i = 0; i < n; ++i) if (p[i] != value) return false;
    return true;
}

static bool blank(unsigned bank) {
    uint8_t page[PAGE];
    for (size_t i = 0; i < PK_BANK_SIZE; i += PAGE) {
        pk_read(bank, i, page, sizeof(page));
        if (!filled(page, sizeof(page), 0xff)) return false;
    }
    return true;
}

static bool write_page(unsigned bank, size_t offset, const uint8_t data[PAGE]) {
    uint8_t readback[PAGE];
    if (!pk_write(bank, offset, data, PAGE)) return false;
    pk_read(bank, offset, readback, PAGE);
    return pk_equal(data, readback, PAGE);
}

void vault_lock(void) {
    unlocked = false;
    pk_wipe(&plain, sizeof(plain));
    pk_wipe(dek, sizeof(dek));
}

static bool fault(void) {
    vault_lock();
    ready = false;
    retries = 0;
    return false;
}

bool vault_ready(void) { return ready; }
bool vault_has_pin(void) { return ready && active != NO_BANK; }
bool vault_unlocked(void) { return ready && unlocked; }
uint8_t vault_retries(void) { return retries; }
size_t vault_count(void) { return vault_unlocked() ? plain.count : 0; }

const pk_credential *vault_get(size_t i) {
    return i < vault_count() ? &plain.records[i] : NULL;
}

// Each PIN attempt first spends an erased page. Only a fully programmed second
// page resets the counter. Interrupted writes spend a try, never grant one.
static bool scan_journal(void) {
    uint8_t first[PAGE], second[PAGE];
    retries = RETRIES;
    next_pair = 0;
    for (size_t i = 0; i < JOURNAL_PAIRS; ++i) {
        size_t off = BODY_BYTES + i * 2 * PAGE;
        pk_read(active, off, first, PAGE);
        pk_read(active, off + PAGE, second, PAGE);
        if (filled(first, PAGE, 0xff)) {
            if (!filled(second, PAGE, 0xff)) return false;
            continue;
        }
        if (next_pair != i || retries == 0) return false;
        ++next_pair;
        --retries;
        if (filled(second, PAGE, 0)) {
            if (!filled(first, PAGE, 0)) return false;
            retries = RETRIES;
        }
    }
    return JOURNAL_PAIRS - next_pair >= retries;
}

static bool checksum_ok(const uint8_t commit[PAGE]) {
    uint8_t hash[32];
    return pk_equal(disk.image.key.magic, magic, 8) &&
           pk_equal(disk.image.generation, commit + 32, 4) &&
           get32(disk.image.key.rounds) == VAULT_KDF_ROUNDS &&
           pk_sha256(disk.pages, BODY_BYTES, hash) &&
           pk_equal(hash, commit, sizeof(hash));
}

bool vault_init(void) {
    fault();
    active = NO_BANK;
    cleanup_pending = false;
    uint32_t latest = 0, damaged = 0;
    for (unsigned bank = 0; bank < 2; ++bank) {
        uint8_t commit[PAGE];
        pk_read(bank, COMMIT_OFF, commit, PAGE);
        if (!filled(commit + 40, PAGE - 40, 0)) continue;
        pk_read(bank, 0, disk.pages, BODY_BYTES);
        // Erase runs from the beginning of a bank toward its commit page.
        // Even a torn first sector must not hide a newer committed snapshot.
        uint32_t gen = get32(commit + 32);
        if (gen != ~get32(commit + 36)) {
            if (filled(disk.pages, PAGE, 0xff)) continue;
            return fault();
        }
        if (!gen || gen == latest) return fault();
        if (!checksum_ok(commit)) {
            damaged = gen;
            continue;
        }
        if (gen > latest) {
            latest = gen;
            active = bank;
        }
    }
    if (active == NO_BANK) {
        // Never reinterpret unrecognized data or a damaged vault as a new board.
        if (!blank(0) || !blank(1)) return fault();
        memset(&disk, 0, sizeof(disk));
        retries = RETRIES;
        next_pair = 0;
    } else {
        // A damaged newest snapshot must never revive an older PIN or record.
        if (damaged >= latest) return fault();
        pk_read(active, 0, disk.pages, BODY_BYTES);
        if (!scan_journal()) return fault();
        cleanup_pending = !blank(active ^ 1u);
    }
    ready = true;
    return true;
}

bool vault_reset(void) {
    // The CTAP layer enforces the boot deadline and a new physical press.
    unsigned last = active == NO_BANK ? 1u : active;
    fault();
    if (!pk_erase(last ^ 1u) || !blank(last ^ 1u) || !pk_erase(last) || !blank(last))
        return false;
    return vault_init();
}

static bool probe_digest(const uint8_t rp[32], const uint8_t id[PK_ID_LEN], uint8_t hash[32]) {
    uint8_t input[32 + PK_ID_LEN];
    memcpy(input, rp, 32);
    memcpy(input + 32, id, PK_ID_LEN);
    return pk_sha256(input, sizeof(input), hash);
}

bool vault_probe(const uint8_t rp[32], const uint8_t id[PK_ID_LEN]) {
    uint8_t hash[32];
    if (!vault_has_pin() || !probe_digest(rp, id, hash)) return false;
    bool found = false;
    for (size_t i = 0; i < PK_MAX_CREDS; ++i)
        found |= pk_equal(hash, disk.image.probes[i], sizeof(hash));
    return found;
}

// Persist the complete fixed-size record set. Unused probe slots are random to
// avoid exposing the credential count. No plaintext ever enters a flash buffer.
static bool persist(void) {
    snapshot *s = &disk.image;
    uint32_t gen = get32(s->generation);
    if (gen == UINT32_MAX || !pk_random(s->nonce, sizeof(s->nonce)) ||
        !pk_random((uint8_t *)s->probes, sizeof(s->probes))) return fault();
    put32(s->generation, gen + 1);
    for (size_t i = 0; i < plain.count; ++i) {
        const pk_credential *c = &plain.records[i];
        if (!probe_digest(c->rp_hash, c->id, s->probes[i])) return fault();
    }
    if (!seal(dek, s->nonce, s, offsetof(snapshot, ciphertext), &plain,
              sizeof(plain), s->ciphertext, s->tag)) return fault();
    memset(disk.pages + sizeof(snapshot), 0, BODY_BYTES - sizeof(snapshot));
    uint8_t commit[PAGE] = {0};
    if (!pk_sha256(disk.pages, BODY_BYTES, commit)) return fault();
    put32(commit + 32, gen + 1);
    put32(commit + 36, ~(gen + 1));
    unsigned next = active == NO_BANK ? 0u : (active ^ 1u);
    if (!blank(next) && (!pk_erase(next) || !blank(next))) return fault();
    for (size_t offset = 0; offset < BODY_BYTES; offset += PAGE) {
        if (!write_page(next, offset, disk.pages + offset)) return fault();
        if ((offset % 4096u) == 0 && !pk_poll()) {
            // Cancel before commit. Remove the staged copy and discard all
            // uncommitted in-memory edits, even during initial PIN setup.
            if (!pk_erase(next) || !blank(next)) return fault();
            (void)vault_init();
            return false;
        }
    }
    // The commit page is programmed last. Until this point the old bank wins.
    if (!write_page(next, COMMIT_OFF, commit)) return fault();
    unsigned old = active;
    active = next;
    cleanup_pending = false;
    next_pair = 0;
    retries = RETRIES;
    if (old != NO_BANK && (!pk_erase(old) || !blank(old))) return fault();
    return true;
}

bool vault_set_pin(const uint8_t hash[16]) {
    if (!ready || (vault_has_pin() && !unlocked)) return false;
    envelope key = {0};
    uint8_t kek[32];
    memcpy(key.magic, magic, sizeof(magic));
    put32(key.rounds, VAULT_KDF_ROUNDS);
    // Rotate both wrapping and data keys on every PIN change.
    bool ok = pk_random(key.salt, sizeof(key.salt)) &&
              pk_random(key.nonce, sizeof(key.nonce)) &&
              derive_kek(hash, key.salt, kek) == 0 &&
              pk_random(dek, sizeof(dek)) &&
              seal(kek, key.nonce, &key, offsetof(envelope, wrapped),
                   dek, sizeof(dek), key.wrapped, key.tag);
    pk_wipe(kek, sizeof(kek));
    if (ok) {
        disk.image.key = key;
        ok = persist();
    }
    vault_lock();
    return ok;
}

static bool sane(const pk_credential *c) {
    return c->user_len && c->user_len <= sizeof(c->user_id) && c->rp_id[0] &&
           memchr(c->rp_id, 0, sizeof(c->rp_id)) &&
           memchr(c->name, 0, sizeof(c->name)) && memchr(c->display, 0, sizeof(c->display));
}

uint8_t vault_unlock(const uint8_t hash[16]) {
    vault_lock();
    if (!ready) return 0x7f;
    if (active == NO_BANK) return 0x35;
    if (!retries) return 0x32;
    snapshot *s = &disk.image;
    envelope *k = &s->key;
    uint8_t kek[32], mark[PAGE] = {0};
    uint8_t status = derive_kek(hash, k->salt, kek);
    if (status) return status;
    size_t off = BODY_BYTES + next_pair * (2 * PAGE);
    if (next_pair >= JOURNAL_PAIRS || !write_page(active, off, mark)) {
        pk_wipe(kek, sizeof(kek));
        goto failed;
    }
    ++next_pair;
    --retries;
    bool ok = unseal(kek, k->nonce, k, offsetof(envelope, wrapped), k->wrapped,
                     sizeof(k->wrapped), k->tag, dek);
    pk_wipe(kek, sizeof(kek));
    if (!ok) return retries ? 0x31 : 0x32;
    if (!unseal(dek, s->nonce, s, offsetof(snapshot, ciphertext), s->ciphertext,
                sizeof(plain), s->tag, &plain) || plain.count > PK_MAX_CREDS) goto failed;
    for (size_t i = 0; i < plain.count; ++i) if (!sane(&plain.records[i])) goto failed;
    // Finish recovery only after authenticating the winning bank. Starting up
    // and merely querying the device must not write or erase any flash.
    if (cleanup_pending) {
        if (!pk_erase(active ^ 1u) || !blank(active ^ 1u)) goto failed;
        cleanup_pending = false;
    }
    // A successful unlock must leave room for all eight future failures.
    if (JOURNAL_PAIRS - next_pair < RETRIES) {
        if (!persist()) goto failed;
    } else if (!write_page(active, off + PAGE, mark)) {
        goto failed;
    }
    retries = RETRIES;
    unlocked = true;
    return 0;
failed:
    fault();
    return 0x7f;
}

bool vault_put(const pk_credential *c) {
    if (!vault_unlocked() || !c || !sane(c)) return false;
    size_t pos = plain.count;
    for (size_t i = 0; i < plain.count; ++i) {
        const pk_credential *r = &plain.records[i];
        if (r->user_len == c->user_len && pk_equal(r->user_id, c->user_id, c->user_len) &&
            pk_equal(r->rp_hash, c->rp_hash, 32)) pos = i;
        else if (pk_equal(r->id, c->id, PK_ID_LEN)) return false;
    }
    if (pos == PK_MAX_CREDS) return false;
    plain.records[pos] = *c;
    if (pos == plain.count) ++plain.count;
    return persist();
}

bool vault_delete(size_t index) {
    if (index >= vault_count()) return false;
    --plain.count;
    memmove(&plain.records[index], &plain.records[index + 1],
            (plain.count - index) * sizeof(pk_credential));
    pk_wipe(&plain.records[plain.count], sizeof(pk_credential));
    return persist();
}
