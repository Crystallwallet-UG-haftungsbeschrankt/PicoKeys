// SPDX-License-Identifier: AGPL-3.0-only
// PicoKeys v2 internal interfaces. No heap ownership crosses these boundaries.
#ifndef PICOKEYS_PK_H
#define PICOKEYS_PK_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define PK_MAX_MSG 2048u   // total CTAPHID CBOR payload including status or command byte
#define PK_MAX_CREDS 32
#define PK_MIN_PIN 8
#define PK_ID_LEN 32
#define PK_BANK_SIZE 32768u
#define PK_PERM_MC 0x01
#define PK_PERM_GA 0x02
#define PK_PERM_CM 0x04
extern const uint8_t pk_aaguid[16];

// Platform. Return 0 on confirmed, otherwise a CTAP status (0x2d cancel, 0x2f timeout).
uint32_t pk_now(void);  // ms since boot, modulo 2^32
uint8_t pk_presence(void); // require release, fresh press and release
bool pk_poll(void); // service HID, PROCESSING keepalive, return false if cancelled (no reentry)
uint32_t pk_channel(void);
bool pk_random(uint8_t *out, size_t n);
void pk_device_id(uint8_t id[8]);
void pk_read(unsigned bank, size_t off, void *out, size_t n);
bool pk_erase(unsigned bank);  // full bank 0 or 1
bool pk_write(unsigned bank, size_t off, const void *data, size_t n); // alignment 256

// Crypto. All return true on success. Private scalar 32 bytes, affine public X||Y 64 bytes.
void pk_wipe(void *p, size_t n);
bool pk_equal(const void *a, const void *b, size_t n);
bool pk_sha256(const void *data, size_t n, uint8_t hash[32]);
bool pk_hmac(const uint8_t key[32], const void *data, size_t n, uint8_t hash[32]);
bool pk_keypair(uint8_t priv[32], uint8_t pub[64]);
bool pk_ecdh(const uint8_t priv[32], const uint8_t peer[64], uint8_t shared[32]);
bool pk_sign(const uint8_t priv[32], const uint8_t hash[32], uint8_t der[80], size_t *len);
bool pk_cbc(bool encrypt, const uint8_t key[32], const uint8_t iv[16], const uint8_t *in, size_t n, uint8_t *out);
bool pk_hkdf(const uint8_t ikm[32], const char *info, uint8_t out[32]); // SHA256, salt 32 zero bytes, no NUL in info

typedef struct {
    uint8_t id[PK_ID_LEN], priv[32], pub[64], rp_hash[32], user_id[64];
    uint8_t user_len;
    char rp_id[254], name[65], display[65]; // NUL terminated
} pk_credential;
// Vault. Single-threaded. No plaintext credential reachable while locked. Return false on fault.
bool vault_init(void);
bool vault_ready(void); // healthy flash incl empty
bool vault_has_pin(void);
uint8_t vault_retries(void);
bool vault_unlocked(void);
void vault_lock(void);
bool vault_set_pin(const uint8_t hash[16]);  // initial setup OR change while unlocked, locks on success
uint8_t vault_unlock(const uint8_t hash[16]); // CTAP status, manages persistent retries on disk
bool vault_reset(void); // erase banks, lock
size_t vault_count(void);
const pk_credential *vault_get(size_t index); // NULL on invalid/locked
bool vault_put(const pk_credential *cred); // insert OR replace same rp_hash + user_id, even when full
bool vault_delete(size_t index);
bool vault_probe(const uint8_t rp[32], const uint8_t id[PK_ID_LEN]);

// CTAP. Only command on pk_ctap includes leading command byte. Response length includes status.
// pk_ctap writes at most PK_MAX_MSG, independent nonoverlapping input and output buffers.
size_t pk_ctap(const uint8_t *request, size_t len, uint8_t *response);
void pk_ctap_clear(void);  // disconnect: call pk_pin_clear(), wipe pending enumeration state
void pk_ctap_invalidate_sequence(void);
void pk_ctap_tick(void);
// PIN command inputs/outputs exclude command and status. *out_len is produced bytes.
uint8_t pk_pin_command(const uint8_t *in, size_t len, uint8_t *out, size_t *out_len);
void pk_pin_clear(void); // invalidate token and shared key, lock vault; keep boot retry counter
void pk_pin_tick(void);  // expire token when idle
bool pk_pin_blocked(void);
// Optional rp_hash = NULL for unrestricted CM, or supply rp hash for CM-scoped requests.
// For MC/GA use bind=true, required permission bit. Returns CTAP status.
uint8_t pk_pin_auth(int protocol, const uint8_t *auth, size_t auth_len,
                    const uint8_t *msg, size_t msg_len, int permission,
                    const uint8_t *rp_hash, bool bind);
void pk_pin_used(void); // consume MC/GA authorization before signing
void pk_pin_finish(void); // wipe records once a consumed session needs no further assertions
#endif
