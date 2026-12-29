// SPDX-License-Identifier: AGPL-3.0-only
// This translation unit is only linked into the single-core RP2350 firmware.
#include "pk.h"
#include "hardware/flash.h"
#include "hardware/structs/trng.h"
#include "hardware/sync.h"
#include "pico/unique_id.h"
#include "pico/time.h"
#include "mbedtls/hmac_drbg.h"

#define STORE_BASE (PICO_FLASH_SIZE_BYTES - 2u * PK_BANK_SIZE)
_Static_assert(PICO_FLASH_SIZE_BYTES == 4u*1024u*1024u, "Pico 2 with 4 MiB required");
_Static_assert(PK_BANK_SIZE % FLASH_SECTOR_SIZE == 0, "Invalid bank alignment");
_Static_assert(PICO_UNIQUE_BOARD_ID_SIZE_BYTES == 8, "Unexpected board ID size");

void pk_device_id(uint8_t dst[8]) {
    pico_unique_board_id_t id;
    pico_get_unique_board_id(&id);
    memcpy(dst, id.id, 8);
}

void pk_read(unsigned bank, size_t off, void *out, size_t n) {
    if (bank > 1 || off > PK_BANK_SIZE || n > PK_BANK_SIZE - off)
        panic("vault read out of range");
    const uint8_t *base = (const uint8_t *)(XIP_BASE + STORE_BASE);
    memcpy(out, base + bank * PK_BANK_SIZE + off, n);
}

// One sector at a time. Never service USB while the XIP bus is offline.
// Finish an erase even if the host disconnects after the new bank committed.
bool pk_erase(unsigned bank) {
    if (bank > 1) return false;
    for (size_t i = 0; i < PK_BANK_SIZE; i += FLASH_SECTOR_SIZE) {
        uint32_t irq = save_and_disable_interrupts();
        flash_range_erase(STORE_BASE + bank * PK_BANK_SIZE + i, FLASH_SECTOR_SIZE);
        restore_interrupts(irq);
        (void)pk_poll();
    }
    return true;
}

bool pk_write(unsigned bank, size_t off, const void *buf, size_t n) {
    if (bank > 1 || n != FLASH_PAGE_SIZE || off % FLASH_PAGE_SIZE ||
        off > PK_BANK_SIZE - n) return false;
    uint8_t page[FLASH_PAGE_SIZE];
    memcpy(page, buf, n);
    uint32_t irq = save_and_disable_interrupts();
    flash_range_program(STORE_BASE + bank * PK_BANK_SIZE + off, page, n);
    restore_interrupts(irq);
    pk_wipe(page, sizeof page);
    return true; // vault verifies readback
}

// Exclusive use of RP2350 TRNG. Leave hardware health tests and the Von
// Neumann conditioner enabled. No clock/board-ID/SDK PRNG entropy fallback.
static bool sample(uint32_t words[6]) {
    uint32_t start = time_us_32();
    const uint32_t errors = TRNG_RNG_ISR_VN_ERR_BITS | TRNG_RNG_ISR_CRNGT_ERR_BITS |
                            TRNG_RNG_ISR_AUTOCORR_ERR_BITS;
    uint32_t polled = start;
    while (!(trng_hw->trng_valid & TRNG_TRNG_VALID_EHR_VALID_BITS)) {
        uint32_t now = time_us_32();
        if ((trng_hw->rng_isr & errors) || now-start > 500000u)
            return false;
        if (now-polled >= 10000u) {
            (void)pk_poll(); // Keep USB alive. Cancellation is not a hardware fault.
            polled = now;
        }
    }
    if (trng_hw->rng_isr & errors) return false;
    for (size_t i=0; i<6; ++i) words[i] = trng_hw->ehr_data[i];
    return true;
}

static int entropy(void *ctx, unsigned char *out, size_t n) {
    (void)ctx;
    uint32_t words[6]={0};
    uint8_t blocks[96], digest[32];
    int result = -1;
    while (n) {
        bool complete = false;
        for (unsigned attempt=0; attempt<3 && !complete; ++attempt) {
            // RP2350 datasheet §12.12.4.1. Wait two reads for SW_RESET.
            // EHR_DATA5 starts the next block. Don't clear latched errors
            // between blocks. On a transient fault discard the whole batch.
            trng_hw->rnd_source_enable = 0;
            trng_hw->trng_sw_reset = 1;
            (void)trng_hw->trng_sw_reset;
            (void)trng_hw->trng_sw_reset;
            trng_hw->trng_debug_control = 0;
            trng_hw->sample_cnt1 = 127;
            trng_hw->rng_icr = TRNG_RNG_ICR_BITS;
            trng_hw->rnd_source_enable = 1;
            size_t i;
            for (i=0; i<4; ++i) {
                if (!sample(words)) break;
                if (i && pk_equal(words,blocks+(i-1)*sizeof words,sizeof words)) goto done;
                memcpy(blocks + i*sizeof words, words, sizeof words);
            }
            complete = i == 4;
        }
        if (!complete || !pk_sha256(blocks,sizeof blocks,digest)) goto done;
        size_t take = n > sizeof digest ? sizeof digest : n;
        memcpy(out,digest,take);
        out += take;
        n -= take;
    }
    result=0;
done:
    trng_hw->rnd_source_enable = 0;
    pk_wipe(words,sizeof words);
    pk_wipe(blocks,sizeof blocks);
    pk_wipe(digest,sizeof digest);
    return result;
}

bool pk_random(uint8_t *out, size_t n) {
    static mbedtls_hmac_drbg_context gen;
    static bool seeded, failed;
    static const unsigned char purpose[] = "PicoKeys 2 RP2350";
    if (failed || n>MBEDTLS_HMAC_DRBG_MAX_REQUEST) return false;
    if (!seeded) {
        mbedtls_hmac_drbg_init(&gen);
        const mbedtls_md_info_t *md=mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
        if (!md || mbedtls_hmac_drbg_seed(&gen,md,entropy,NULL,purpose,sizeof purpose-1)!=0)
            goto fail;
        mbedtls_hmac_drbg_set_reseed_interval(&gen,256);
        seeded=true;
    }
    if (!mbedtls_hmac_drbg_random(&gen,out,n)) return true;
fail:
    pk_wipe(out,n);
    mbedtls_hmac_drbg_free(&gen);
    failed=true;
    return false;
}
