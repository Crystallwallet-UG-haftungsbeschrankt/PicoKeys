// SPDX-License-Identifier: AGPL-3.0-only
#ifndef PK2_CBOR_H
#define PK2_CBOR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// CTAP2 subset, definite lengths only. All views borrow the original buffer.
enum { CB_NONE, CB_INT, CB_BYTES, CB_TEXT, CB_ARRAY, CB_MAP, CB_BOOL, CB_NULL };
typedef struct {
    int type;               // CB_NONE if absent
    int64_t i;              // integer or boolean value
    const uint8_t *p;       // payload for CB_BYTES and CB_TEXT
    size_t n;               // bytes, array length, or number of map pairs
    const uint8_t *raw;     // whole encoded item, including its initial byte
    size_t len;
} cb_val;

bool cb_parse(const uint8_t *buf, size_t len, cb_val *out);
cb_val cb_get(cb_val map, int64_t key);
cb_val cb_find(cb_val map, const char *key);
cb_val cb_at(cb_val array, size_t index);
bool cb_eq(cb_val val, const char *text);
bool cb_utf8(const uint8_t *p, size_t n, size_t *characters);

// The writer latches errors. Never send the buffer if ok == false.
typedef struct {
    uint8_t *buf;
    size_t cap;
    size_t len;
    bool ok;
} cb_writer;
cb_writer cb_init(uint8_t *buf, size_t cap);
void cb_map(cb_writer *w, size_t count);
void cb_array(cb_writer *w, size_t count);
void cb_int(cb_writer *w, int64_t value);
void cb_bool(cb_writer *w, bool value);
void cb_bytes(cb_writer *w, const uint8_t *p, size_t n);
void cb_text(cb_writer *w, const char *s);
void cb_text_n(cb_writer *w, const uint8_t *p, size_t n);
void cb_raw(cb_writer *w, const uint8_t *p, size_t n);

#endif
