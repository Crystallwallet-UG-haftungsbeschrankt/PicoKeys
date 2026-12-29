// SPDX-License-Identifier: AGPL-3.0-only
// PicoKeys v2. Cryptographic operations use the Mbed TLS 3.6 API.
#include "vault_crypto.h"

#include "mbedtls/aes.h"
#include "mbedtls/constant_time.h"
#include "mbedtls/ecdh.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/gcm.h"
#include "mbedtls/hkdf.h"
#include "mbedtls/md.h"
#include "mbedtls/platform_util.h"
#include "mbedtls/sha256.h"

static int random_bytes(void *unused, unsigned char *dst, size_t n) {
    (void)unused;
    return pk_random(dst, n) ? 0 : MBEDTLS_ERR_ECP_RANDOM_FAILED;
}

void pk_wipe(void *p, size_t n) {
    if (n) mbedtls_platform_zeroize(p, n);
}

bool pk_equal(const void *a, const void *b, size_t n) {
    return !n || mbedtls_ct_memcmp(a, b, n) == 0;
}

bool pk_sha256(const void *data, size_t n, uint8_t hash[32]) {
    return mbedtls_sha256(data, n, hash, 0) == 0;
}

bool pk_hmac(const uint8_t key[32], const void *data, size_t n, uint8_t hash[32]) {
    const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    return md && mbedtls_md_hmac(md, key, 32, data, n, hash) == 0;
}

bool pk_hkdf(const uint8_t ikm[32], const char *info, uint8_t out[32]) {
    static const uint8_t salt[32] = {0};
    const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    return md && mbedtls_hkdf(md, salt, sizeof(salt), ikm, 32, (const uint8_t *)info,
                              strlen(info), out, 32) == 0;
}

bool pk_keypair(uint8_t priv[32], uint8_t pub[64]) {
    mbedtls_ecp_keypair key;
    uint8_t point[65];
    size_t n;
    mbedtls_ecp_keypair_init(&key);
    bool ok = mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, &key, random_bytes, NULL) == 0 &&
              mbedtls_ecp_write_key_ext(&key, &n, priv, 32) == 0 && n == 32 &&
              mbedtls_ecp_write_public_key(&key, MBEDTLS_ECP_PF_UNCOMPRESSED, &n,
                                           point, sizeof(point)) == 0 &&
              n == sizeof(point) && point[0] == 4;
    if (ok) {
        memcpy(pub, point + 1, 64);
    } else {
        pk_wipe(priv, 32);
        pk_wipe(pub, 64);
    }
    mbedtls_ecp_keypair_free(&key);
    return ok;
}

bool pk_ecdh(const uint8_t priv[32], const uint8_t peer[64], uint8_t shared[32]) {
    uint8_t point[65] = {4};
    memcpy(point + 1, peer, 64);
    mbedtls_ecp_group group;
    mbedtls_ecp_point remote;
    mbedtls_mpi d, z;
    mbedtls_ecp_group_init(&group);
    mbedtls_ecp_point_init(&remote);
    mbedtls_mpi_init(&d);
    mbedtls_mpi_init(&z);
    bool ok = mbedtls_ecp_group_load(&group, MBEDTLS_ECP_DP_SECP256R1) == 0 &&
              mbedtls_ecp_point_read_binary(&group, &remote, point, sizeof(point)) == 0 &&
              mbedtls_ecp_check_pubkey(&group, &remote) == 0 &&
              mbedtls_mpi_read_binary(&d, priv, 32) == 0 &&
              mbedtls_ecp_check_privkey(&group, &d) == 0 &&
              mbedtls_ecdh_compute_shared(&group, &z, &remote, &d, random_bytes, NULL) == 0 &&
              mbedtls_mpi_write_binary(&z, shared, 32) == 0;
    if (!ok) pk_wipe(shared, 32);
    mbedtls_mpi_free(&z);
    mbedtls_mpi_free(&d);
    mbedtls_ecp_point_free(&remote);
    mbedtls_ecp_group_free(&group);
    return ok;
}

bool pk_sign(const uint8_t priv[32], const uint8_t hash[32], uint8_t der[80], size_t *len) {
    mbedtls_ecdsa_context key;
    mbedtls_ecdsa_init(&key);
    bool ok = mbedtls_ecp_read_key(MBEDTLS_ECP_DP_SECP256R1, &key, priv, 32) == 0 &&
              mbedtls_ecdsa_write_signature(&key, MBEDTLS_MD_SHA256, hash, 32, der, 80, len,
                                            random_bytes, NULL) == 0;
    if (!ok) {
        pk_wipe(der, 80);
        *len = 0;
    }
    mbedtls_ecdsa_free(&key);
    return ok;
}

bool pk_cbc(bool encrypt, const uint8_t key[32], const uint8_t iv[16], const uint8_t *in,
            size_t n, uint8_t *out) {
    if (!n || n % 16) return false;
    mbedtls_aes_context ctx;
    uint8_t local_iv[16];
    memcpy(local_iv, iv, sizeof(local_iv));
    mbedtls_aes_init(&ctx);
    int status = encrypt ? mbedtls_aes_setkey_enc(&ctx, key, 256)
                         : mbedtls_aes_setkey_dec(&ctx, key, 256);
    bool ok = status == 0 && mbedtls_aes_crypt_cbc(&ctx,
              encrypt ? MBEDTLS_AES_ENCRYPT : MBEDTLS_AES_DECRYPT, n, local_iv, in, out) == 0;
    mbedtls_aes_free(&ctx);
    pk_wipe(local_iv, sizeof(local_iv));
    if (!ok) pk_wipe(out, n);
    return ok;
}

bool seal(const uint8_t key[32], const uint8_t nonce[12], const void *aad, size_t aad_len,
          const void *plain, size_t len, uint8_t *cipher, uint8_t tag[16]) {
    mbedtls_gcm_context g;
    mbedtls_gcm_init(&g);
    bool ok = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256) == 0 &&
              mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, len, nonce, 12, aad,
                                        aad_len, plain, cipher, 16, tag) == 0;
    mbedtls_gcm_free(&g);
    return ok;
}

bool unseal(const uint8_t key[32], const uint8_t nonce[12], const void *aad, size_t aad_len,
            const uint8_t *cipher, size_t len, const uint8_t tag[16], void *plain) {
    mbedtls_gcm_context g;
    mbedtls_gcm_init(&g);
    bool ok = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, 256) == 0 &&
              mbedtls_gcm_auth_decrypt(&g, len, nonce, 12, aad, aad_len, tag, 16,
                                        cipher, plain) == 0;
    mbedtls_gcm_free(&g);
    if (!ok) pk_wipe(plain, len);
    return ok;
}

// RFC 8018 §5.2, exactly one output block. Use Mbed TLS HMAC directly so
// long-running derivations can issue HID keepalives and honor CTAPHID_CANCEL.
// The board ID binds the format to this unit. It is not secret.
uint8_t derive_kek(const uint8_t pin_hash[16], const uint8_t salt[16], uint8_t out[32]) {
    static const uint8_t domain[] = "PicoKeys 2 KEK";
    static const uint8_t first_block[] = {0, 0, 0, 1};
    const mbedtls_md_info_t *md = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    mbedtls_md_context_t ctx;
    uint8_t id[8], u[32], status = 0x7f;
    pk_device_id(id);
    mbedtls_md_init(&ctx);
    if (!md || mbedtls_md_setup(&ctx, md, 1) ||
        mbedtls_md_hmac_starts(&ctx, pin_hash, 16) ||
        mbedtls_md_hmac_update(&ctx, domain, sizeof(domain) - 1) ||
        mbedtls_md_hmac_update(&ctx, id, sizeof(id)) ||
        mbedtls_md_hmac_update(&ctx, salt, 16) ||
        mbedtls_md_hmac_update(&ctx, first_block, sizeof(first_block)) ||
        mbedtls_md_hmac_finish(&ctx, u)) goto done;
    memcpy(out, u, sizeof(u));
    for (unsigned i = 1; i < VAULT_KDF_ROUNDS; ++i) {
        if (!(i % 64u) && !pk_poll()) {
            status = 0x2d;
            goto done;
        }
        if (mbedtls_md_hmac_reset(&ctx) || mbedtls_md_hmac_update(&ctx, u, sizeof(u)) ||
            mbedtls_md_hmac_finish(&ctx, u)) goto done;
        for (size_t j = 0; j < sizeof(u); ++j) out[j] ^= u[j];
    }
    status = 0;
done:
    mbedtls_md_free(&ctx);
    pk_wipe(u, sizeof(u));
    if (status) pk_wipe(out, 32);
    return status;
}
