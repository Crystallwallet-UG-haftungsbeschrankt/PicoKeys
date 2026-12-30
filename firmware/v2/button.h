// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PICOKEYS_BUTTON_H
#define PICOKEYS_BUTTON_H
#include <stdbool.h>
#include <stdint.h>

// Idle is steady on. Begin every indication with a full dark interval so
// a new confirmation prompt is immediately visible, even during a wink.
typedef struct {
    uint32_t since, interval;
} pk_led;

static inline bool pk_led_level(pk_led *led, uint32_t now, bool waiting, bool wink) {
    uint32_t interval = waiting ? 180u : wink ? 65u : 0u;
    if (led->interval != interval) {
        led->interval = interval;
        led->since = now;
    }
    return !interval || ((now - led->since) / interval) % 2u != 0;
}

// Each operation starts disarmed. A key held before the prompt, a bouncing
// contact, or the release of a cancelled press must never authorize a request.
typedef struct {
    enum { NEED_RELEASE, NEED_PRESS, NEED_FINAL_RELEASE } phase;
    bool tracking;
    uint32_t stable_since;
} pk_button;

static inline bool pk_button_sample(pk_button *key, bool down, uint32_t now) {
    if (down != (key->phase == NEED_PRESS)) {
        key->tracking = false;
        return false;
    }
    if (!key->tracking) {
        key->tracking = true;
        key->stable_since = now;
    }
    if (now - key->stable_since < 20u) return false;
    key->tracking = false;
    if (key->phase == NEED_FINAL_RELEASE) {
        key->phase = NEED_PRESS;
        return true;
    }
    key->phase = key->phase == NEED_RELEASE ? NEED_PRESS : NEED_FINAL_RELEASE;
    return false;
}
#endif
