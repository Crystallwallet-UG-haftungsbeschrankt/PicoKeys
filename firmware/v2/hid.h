// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PICOKEYS_HID_H
#define PICOKEYS_HID_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define PK_HID_FRAME 64u
#define PK_HID_LIMIT (57u + 128u * 59u)

// Single-threaded USB/host adapter. Only process() calls the CTAP application.
// Times are monotonic milliseconds modulo 2^32. No calls from interrupts.
void pk_hid_reset(void); // invalidate/abort on transport loss
void pk_hid_receive(const uint8_t *frame, size_t length, uint32_t now);
void pk_hid_process(uint32_t now);
bool pk_hid_poll(uint32_t now, bool waiting_for_touch);
bool pk_hid_idle(void);
bool pk_hid_winking(uint32_t now);
// Peek a report and commit it immediately after a successful USB submission.
bool pk_hid_peek(uint8_t frame[PK_HID_FRAME]);
void pk_hid_sent(uint32_t now);
#endif
