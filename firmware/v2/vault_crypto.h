// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PICOKEYS_VAULT_CRYPTO_H
#define PICOKEYS_VAULT_CRYPTO_H

#include "pk.h"

// Keep these internal. Callers must never persist the PIN hash or the derived KEK.
#define VAULT_KDF_ROUNDS 32768u
uint8_t derive_kek(const uint8_t pin_hash[16], const uint8_t salt[16], uint8_t out[32]);
bool seal(const uint8_t key[32], const uint8_t nonce[12], const void *aad, size_t aad_len,
          const void *plain, size_t len, uint8_t *cipher, uint8_t tag[16]);
bool unseal(const uint8_t key[32], const uint8_t nonce[12], const void *aad, size_t aad_len,
            const uint8_t *cipher, size_t len, const uint8_t tag[16], void *plain);

#endif
