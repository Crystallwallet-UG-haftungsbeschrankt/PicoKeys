// SPDX-License-Identifier: AGPL-3.0-only
// Host-only tests. Link with cbor.c.
#include "cbor.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); } } while (0)

static void integers(void) {
    static const int64_t limits[] = {
        0, 23, 24, 255, 256, 65535, 65536, UINT32_MAX, INT64_C(4294967296), INT64_MAX
    };
    static const size_t widths[] = {1, 1, 2, 2, 3, 3, 5, 5, 9, 9};
    for (size_t i = 0; i < sizeof limits / sizeof limits[0]; i++) {
        for (int negative = 0; negative <= 1; negative++) {
            uint8_t bytes[9];
            cb_writer w = cb_init(bytes, sizeof bytes);
            int64_t n = negative ? -1 - limits[i] : limits[i];
            cb_int(&w, n);
            CHECK(w.ok && w.len == widths[i]);
            cb_val value;
            CHECK(cb_parse(bytes, w.len, &value));
            CHECK(value.type == CB_INT && value.i == n && value.len == w.len);
        }
    }
}

static void containers(void) {
    static const uint8_t encoded[] = {
        0xa3, 0x01, 0x82, 0x02, 0x01, 0x18, 0x20, 0x20, 0x21, 0xa3,
        0x62, 'i', 'd', 0x42, 0xaa, 0xbb, 0x62, 'u', 'p', 0xf5,
        0x64, 'n', 'a', 'm', 'e', 0x63, 'J', 0xc3, 0xb6
    };
    uint8_t bytes[sizeof encoded + 1];
    static const uint8_t id[] = {0xaa, 0xbb};
    for (size_t cap = 0; cap <= sizeof encoded; cap++) {
        memset(bytes, 0xee, sizeof bytes);
        cb_writer w = cb_init(bytes, cap);
        cb_map(&w, 3);
        cb_int(&w, 1); cb_array(&w, 2); cb_int(&w, 2); cb_int(&w, 1);
        cb_int(&w, 32); cb_int(&w, -1);
        cb_int(&w, -2); cb_map(&w, 3);
        cb_text(&w, "id"); cb_bytes(&w, id, sizeof id);
        cb_text(&w, "up"); cb_bool(&w, true);
        cb_text(&w, "name"); cb_text(&w, "J\xc3\xb6");
        CHECK(w.ok == (cap == sizeof encoded));
        CHECK(w.len <= cap && bytes[cap] == 0xee);
        size_t used = w.len;
        cb_int(&w, 0);
        CHECK(!w.ok && w.len == used && bytes[cap] == 0xee);
    }
    CHECK(!memcmp(bytes, encoded, sizeof encoded));
    cb_val map;
    for (size_t n = 0; n < sizeof encoded; ++n) {
        CHECK(!cb_parse(bytes, n, &map));
        CHECK(map.type == CB_NONE);
    }
    CHECK(!cb_parse(bytes, sizeof bytes, &map));
    CHECK(cb_parse(bytes, sizeof encoded, &map));
    CHECK(map.type == CB_MAP && map.n == 3 && map.raw == bytes);
    cb_val list = cb_get(map, 1), user = cb_get(map, -2);
    CHECK(list.type == CB_ARRAY && list.n == 2);
    CHECK(cb_at(list, 0).i == 2 && cb_at(list, 1).i == 1);
    CHECK(!cb_at(list, 2).type && !cb_at(map, 0).type);
    CHECK(cb_get(map, 32).i == -1 && !cb_get(map, 2).type);
    cb_val data = cb_find(user, "id"), up = cb_find(user, "up");
    CHECK(data.type == CB_BYTES && data.n == sizeof id && !memcmp(data.p, id, sizeof id));
    CHECK(up.type == CB_BOOL && up.i == 1 && !cb_find(user, "uv").type);
    CHECK(cb_eq(cb_find(user, "name"), "J\xc3\xb6") && !cb_eq(data, "id"));
}

static void validation(void) {
    cb_val v;
    const uint8_t nested[] = {0x81, 0x81, 0x81, 0x81, 0x81, 0xf6};
    CHECK(cb_parse(nested + 1, sizeof nested - 1, &v));
    CHECK(!cb_parse(nested, sizeof nested, &v));
    const uint8_t utf8[] = {0, 0xc2, 0x80, 0xe0, 0xa0, 0x80, 0xf4, 0x8f, 0xbf, 0xbf};
    size_t count = 0;
    CHECK(cb_utf8(utf8, sizeof utf8, &count) && count == 4);
    CHECK(!cb_utf8(utf8, sizeof utf8 - 1, NULL));
    uint8_t bytes[2048];
    cb_writer w = cb_init(bytes, sizeof bytes);
    cb_text_n(&w, (const uint8_t *)"\xed\xa0\x80", 3);
    CHECK(!w.ok && !w.len);
    memset(bytes, 0, sizeof bytes);
    bytes[0] = 0x99; bytes[1] = 0x07; bytes[2] = 0xfd;
    CHECK(cb_parse(bytes, sizeof bytes, &v));
    CHECK(v.n == 2045 && cb_at(v, 2044).type == CB_INT);
    ++bytes[2];
    CHECK(!cb_parse(bytes, sizeof bytes, &v));

#define INVALID(...) do { const uint8_t bad[] = {__VA_ARGS__}; \
    CHECK(!cb_parse(bad, sizeof bad, &v) && v.type == CB_NONE); } while (0)
    INVALID(0x18, 0x17);
    INVALID(0x39, 0, 0xff);
    INVALID(0x1a, 0, 0, 0xff, 0xff);
    INVALID(0x1b, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff);
    INVALID(0x1b, 0x80, 0, 0, 0, 0, 0, 0, 0);
    INVALID(0x5b, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff);
    INVALID(0x58, 1, 0);
    INVALID(0x61, 0x80);
    INVALID(0x62, 0xc0, 0x80);
    INVALID(0x63, 0xe0, 0x9f, 0x80);
    INVALID(0x63, 0xed, 0xa0, 0x80);
    INVALID(0x64, 0xf0, 0x8f, 0x80, 0x80);
    INVALID(0x64, 0xf4, 0x90, 0x80, 0x80);
    INVALID(0xa2, 1, 2, 1, 3);  // duplicate key
    INVALID(0xa2, 2, 2, 1, 3);  // wrong order
    INVALID(0xa2, 0x61, 'a', 2, 0x61, 'a', 3);
    INVALID(0xa2, 0x62, 'a', 'a', 2, 0x61, 'z', 3);
    INVALID(0xa1, 0xf5, 0);
    INVALID(0x9f, 0xff);
    INVALID(0xc0, 0x60);
    INVALID(0xf9, 0x3c, 0x00);
    INVALID(0xff);
#undef INVALID
}

int main(void) {
    integers();
    containers();
    validation();
    puts("PASS: CBOR canonical encoding, lookup, integer limits, UTF-8, bounds, malformed inputs");
    return 0;
}
