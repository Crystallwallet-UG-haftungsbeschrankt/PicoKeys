// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PICOKEYS_BUTTON_H
#define PICOKEYS_BUTTON_H
#include <stdbool.h>
#include <stdint.h>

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
