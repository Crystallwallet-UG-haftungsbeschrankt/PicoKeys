// SPDX-License-Identifier: AGPL-3.0-only
// A borrowing decoder for the CTAP2 subset of CBOR (CTAP 2.2, section 8).
#include "cbor.h"
#include <string.h>

bool cb_utf8(const uint8_t *p, size_t n, size_t *characters) {
    if (!p && n) return false;
    size_t count = 0;
    while (n) {
        uint8_t c = *p++;
        n--;
        count++;
        if (c < 0x80) continue;
        if (c < 0xc2 || c > 0xf4) return false;
        unsigned more = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
        if (n < more) return false;
        // Exclude overlong sequences, surrogates, and values above U+10FFFF.
        if ((c == 0xe0 && p[0] < 0xa0) || (c == 0xed && p[0] > 0x9f) ||
            (c == 0xf0 && p[0] < 0x90) || (c == 0xf4 && p[0] > 0x8f)) return false;
        n -= more;
        while (more--) if ((*p++ & 0xc0) != 0x80) return false;
    }
    if (characters) *characters = count;
    return true;
}

static bool read_item(const uint8_t **cursor, const uint8_t *end, unsigned depth, cb_val *v) {
    const uint8_t *p = *cursor;
    if (p >= end) return false;
    *v = (cb_val){.raw = p};
    uint8_t tag = *p++, major = tag >> 5, ai = tag & 31;
    uint64_t value = ai;
    if (ai >= 24) {
        if (ai > 27) return false; // includes breaks and indefinite lengths
        unsigned bytes = 1u << (ai - 24);
        if ((size_t)(end - p) < bytes) return false;
        value = 0;
        for (unsigned j = 0; j < bytes; j++) value = (value << 8) | *p++;
        if (value < 24 || (bytes > 1 && !(value >> (4 * bytes)))) return false;
    }
    if (major < 2) {
        if (value > INT64_MAX) return false;
        v->type = CB_INT;
        v->i = major ? -1 - (int64_t)value : (int64_t)value;
    } else if (major < 6) {
        // Each definite-length entry occupies at least one byte.
        if (value > (size_t)(end - p)) return false;
        v->p = p;
        v->n = (size_t)value;
        if (major < 4) {
            v->type = major == 2 ? CB_BYTES : CB_TEXT;
            if (major == 3 && !cb_utf8(p, v->n, NULL)) return false;
            p += v->n;
        } else {
            if (depth >= 4) return false;
            v->type = major == 4 ? CB_ARRAY : CB_MAP;
            const uint8_t *prev = NULL;
            size_t prev_len = 0;
            for (size_t j = 0; j < v->n; j++) {
                cb_val item;
                if (major == 5) {
                    if (!read_item(&p, end, depth + 1, &item)) return false;
                    if (item.type != CB_INT && item.type != CB_TEXT && item.type != CB_BYTES)
                        return false;
                    // For these key types, bytewise ordering is CTAP ordering.
                    if (prev) {
                        size_t n = prev_len < item.len ? prev_len : item.len;
                        int cmp = memcmp(prev, item.raw, n);
                        if (cmp > 0 || (!cmp && prev_len >= item.len)) return false;
                    }
                    prev = item.raw;
                    prev_len = item.len;
                }
                if (!read_item(&p, end, depth + 1, &item)) return false;
            }
        }
    } else if (tag == 0xf4 || tag == 0xf5) {
        v->type = CB_BOOL;
        v->i = tag == 0xf5;
    } else if (tag == 0xf6) {
        v->type = CB_NULL;
    } else {
        return false;
    }
    v->len = (size_t)(p - v->raw);
    *cursor = p;
    return true;
}

bool cb_parse(const uint8_t *buf, size_t len, cb_val *out) {
    if (!out) return false;
    *out = (cb_val){0};
    if (!buf || !len) return false;
    const uint8_t *p = buf;
    cb_val item;
    if (!read_item(&p, buf + len, 0, &item) || p != buf + len) return false;
    *out = item;
    return true;
}

bool cb_eq(cb_val val, const char *text) {
    return val.type == CB_TEXT && text && strlen(text) == val.n && !memcmp(val.p, text, val.n);
}

static cb_val lookup(cb_val map, int64_t key, const char *text) {
    if (map.type == CB_MAP) {
        const uint8_t *p = map.p, *end = map.raw + map.len;
        for (size_t i = 0; i < map.n; i++) {
            cb_val k, v;
            if (!read_item(&p, end, 1, &k) || !read_item(&p, end, 1, &v)) break;
            if (text ? cb_eq(k, text) : (k.type == CB_INT && k.i == key)) return v;
        }
    }
    return (cb_val){0};
}

cb_val cb_get(cb_val map, int64_t key) { return lookup(map, key, NULL); }
cb_val cb_find(cb_val map, const char *key) { return lookup(map, 0, key); }

cb_val cb_at(cb_val array, size_t index) {
    if (array.type == CB_ARRAY && index < array.n) {
        const uint8_t *p = array.p;
        for (size_t i = 0; i <= index; i++) {
            cb_val val;
            if (!read_item(&p, array.raw + array.len, 1, &val)) break;
            if (i == index) return val;
        }
    }
    return (cb_val){0};
}

cb_writer cb_init(uint8_t *buf, size_t cap) {
    return (cb_writer){.buf = buf, .cap = cap, .ok = (buf != NULL)};
}

void cb_raw(cb_writer *w, const uint8_t *p, size_t n) {
    if (!w->ok || n > w->cap - w->len || (!p && n)) {
        w->ok = false;
        return;
    }
    if (n) memcpy(w->buf + w->len, p, n);
    w->len += n;
}

static void emit(cb_writer *w, unsigned major, uint64_t value) {
    uint8_t bytes[9];
    unsigned n = value < 24 ? 0 : value <= UINT8_MAX ? 1 :
                 value <= UINT16_MAX ? 2 : value <= UINT32_MAX ? 4 : 8;
    unsigned ai = !n ? (unsigned)value : n == 1 ? 24 : n == 2 ? 25 : n == 4 ? 26 : 27;
    bytes[0] = (uint8_t)((major << 5) | ai);
    for (unsigned i = n; i; i--) {
        bytes[i] = (uint8_t)value;
        value >>= 8;
    }
    cb_raw(w, bytes, 1 + n);
}

void cb_map(cb_writer *w, size_t count) { emit(w, 5, count); }
void cb_array(cb_writer *w, size_t count) { emit(w, 4, count); }
void cb_int(cb_writer *w, int64_t value) {
    if (value >= 0) emit(w, 0, (uint64_t)value);
    else emit(w, 1, (uint64_t)(-1 - value));
}
void cb_bool(cb_writer *w, bool value) { emit(w, 7, value ? 21 : 20); }
void cb_bytes(cb_writer *w, const uint8_t *p, size_t n) {
    emit(w, 2, n);
    cb_raw(w, p, n);
}
void cb_text_n(cb_writer *w, const uint8_t *p, size_t n) {
    if (!w->ok || n > w->cap - w->len || !cb_utf8(p, n, NULL)) {
        w->ok = false;
        return;
    }
    emit(w, 3, n);
    cb_raw(w, p, n);
}
void cb_text(cb_writer *w, const char *s) {
    cb_text_n(w, (const uint8_t *)s, strlen(s));
}
