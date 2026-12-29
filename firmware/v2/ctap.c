// SPDX-License-Identifier: AGPL-3.0-only
// PicoKeys v2: CTAP2 command handlers for a single, displayless authenticator.
// The transport owns request/response memory until the command returns.
#include "pk.h"
#include "cbor.h"

const uint8_t pk_aaguid[16] = {
    0x8b, 0xf7, 0x3a, 0x0c, 0x54, 0x9d, 0x43, 0x34,
    0x9f, 0xc1, 0x36, 0x14, 0xa5, 0xfe, 0x26, 0x48
};

enum {
    OK = 0, INVALID_COMMAND = 1, INVALID_PARAM = 2, INVALID_LENGTH = 3,
    UNEXPECTED_TYPE = 0x11, INVALID_CBOR = 0x12, MISSING_PARAM = 0x14,
    LIMIT = 0x15, EXCLUDED = 0x19, UNSUPPORTED_ALG = 0x26,
    FULL = 0x28, UNSUPPORTED_OPTION = 0x2b, INVALID_OPTION = 0x2c,
    CANCEL = 0x2d, NO_CREDS = 0x2e, NOT_ALLOWED = 0x30, PIN_INVALID = 0x31,
    AUTH_INVALID = 0x33, PIN_NOT_SET = 0x35, PIN_REQUIRED = 0x36,
    TOO_LARGE = 0x39, INVALID_SUBCOMMAND = 0x3e, FAILURE = 0x7f
};
enum { CMD_MAKE = 1, CMD_GET = 2, CMD_INFO = 4, CMD_PIN = 6, CMD_RESET = 7,
       CMD_NEXT = 8, CMD_MANAGE = 10, CMD_SELECT = 11 };
enum { CM_METADATA = 1, CM_RPS, CM_NEXT_RP, CM_KEYS, CM_NEXT_KEY, CM_DELETE, CM_UPDATE };
enum { MAX_LIST = 32, AUTH_LEN = 37, FLAG_UP = 1, FLAG_UV = 4, FLAG_AT = 0x40 };
enum { SEQ_NONE, SEQ_ASSERTIONS, SEQ_RPS, SEQ_KEYS };

// Keep indexes only. Never copy a private key into continuation state.
static struct {
    uint32_t channel, last;
    unsigned kind;
    size_t count, next;
    uint8_t indices[PK_MAX_CREDS];
    uint8_t client[32];
} seq;
static bool reset_window_closed;

void pk_ctap_invalidate_sequence(void) {
    pk_wipe(&seq, sizeof(seq));
    pk_pin_finish();
}

void pk_ctap_clear(void) {
    pk_ctap_invalidate_sequence();
    pk_pin_clear();
}

void pk_ctap_tick(void) {
    uint32_t now = pk_now();
    // Latch closed across USB reconnects and 32-bit millisecond rollover.
    if (now >= 10000u) reset_window_closed = true;
    if (seq.kind && (now - seq.last >= 30000u || !vault_unlocked()))
        pk_ctap_invalidate_sequence();
}

static void option(cb_writer *w, const char *name, bool value) {
    cb_text(w, name);
    cb_bool(w, value);
}

static void get_info(cb_writer *w) {
    cb_map(w, 10);
    cb_int(w, 1); cb_array(w, 2);
    cb_text(w, "FIDO_2_0"); cb_text(w, "FIDO_2_1");
    cb_int(w, 3); cb_bytes(w, pk_aaguid, sizeof(pk_aaguid));
    cb_int(w, 4); cb_map(w, 8);
    option(w, "rk", true);
    option(w, "up", true);
    option(w, "plat", false);
    option(w, "alwaysUv", true);
    option(w, "credMgmt", true);
    option(w, "clientPin", vault_has_pin());
    option(w, "pinUvAuthToken", true);
    option(w, "makeCredUvNotRqd", false);
    cb_int(w, 5); cb_int(w, PK_MAX_MSG);
    cb_int(w, 6); cb_array(w, 2); cb_int(w, 2); cb_int(w, 1);
    cb_int(w, 7); cb_int(w, MAX_LIST);
    cb_int(w, 8); cb_int(w, PK_ID_LEN);
    cb_int(w, 9); cb_array(w, 1); cb_text(w, "usb");
    cb_int(w, 10); cb_array(w, 1); cb_map(w, 2);
    cb_text(w, "alg"); cb_int(w, -7);
    cb_text(w, "type"); cb_text(w, "public-key");
    cb_int(w, 13); cb_int(w, PK_MIN_PIN);
}

static void descriptor(cb_writer *w, const uint8_t id[PK_ID_LEN]) {
    cb_map(w, 2);
    cb_text(w, "id"); cb_bytes(w, id, PK_ID_LEN);
    cb_text(w, "type"); cb_text(w, "public-key");
}

static void public_key(cb_writer *w, const uint8_t pub[64]) {
    cb_map(w, 5);
    cb_int(w, 1); cb_int(w, 2);     // EC2
    cb_int(w, 3); cb_int(w, -7);    // ES256
    cb_int(w, -1); cb_int(w, 1);    // P-256
    cb_int(w, -2); cb_bytes(w, pub, 32);
    cb_int(w, -3); cb_bytes(w, pub + 32, 32);
}

static void user_entity(cb_writer *w, const pk_credential *c, bool names) {
    bool name = names && c->name[0], display = names && c->display[0];
    cb_map(w, 1u + name + display);
    cb_text(w, "id"); cb_bytes(w, c->user_id, c->user_len);
    if (name) { cb_text(w, "name"); cb_text(w, c->name); }
    if (display) { cb_text(w, "displayName"); cb_text(w, c->display); }
}

static uint8_t read_name(cb_val value, char dest[65]) {
    memset(dest, 0, 65);
    if (!value.type) return OK;
    if (value.type != CB_TEXT) return UNEXPECTED_TYPE;
    if (memchr(value.p, 0, value.n)) return INVALID_PARAM;
    size_t n = value.n;
    if (n > 64) {
        n = 64;
        // Back up to the start of the first omitted UTF-8 character.
        while (n && (value.p[n] & 0xc0) == 0x80) n--;
    }
    memcpy(dest, value.p, n);
    return OK;
}

static uint8_t read_user(cb_val user, pk_credential *c, bool update) {
    if (!user.type) return MISSING_PARAM;
    if (user.type != CB_MAP) return UNEXPECTED_TYPE;
    cb_val id = cb_find(user, "id");
    if (!id.type) return MISSING_PARAM;
    if (id.type != CB_BYTES) return UNEXPECTED_TYPE;
    if (!id.n || id.n > sizeof(c->user_id)) return INVALID_LENGTH;
    if (update && (id.n != c->user_len || !pk_equal(id.p, c->user_id, id.n)))
        return INVALID_PARAM;
    memcpy(c->user_id, id.p, id.n);
    c->user_len = (uint8_t)id.n;
    uint8_t status = read_name(cb_find(user, "name"), c->name);
    return status ? status : read_name(cb_find(user, "displayName"), c->display);
}

static uint8_t read_descriptor(cb_val d, const uint8_t **id) {
    *id = NULL;
    if (!d.type) return MISSING_PARAM;
    if (d.type != CB_MAP) return UNEXPECTED_TYPE;
    cb_val t = cb_find(d, "type"), v = cb_find(d, "id");
    if (!t.type || !v.type) return MISSING_PARAM;
    if (t.type != CB_TEXT || v.type != CB_BYTES) return UNEXPECTED_TYPE;
    if (v.n == PK_ID_LEN && cb_eq(t, "public-key")) *id = v.p;
    return OK;
}

static uint8_t check_algorithms(cb_val array) {
    if (!array.type) return MISSING_PARAM;
    if (array.type != CB_ARRAY) return UNEXPECTED_TYPE;
    if (array.n > MAX_LIST) return LIMIT;
    bool supported = false;
    for (size_t i = 0; i < array.n; i++) {
        cb_val item = cb_at(array, i);
        if (item.type != CB_MAP) return UNEXPECTED_TYPE;
        cb_val type = cb_find(item, "type"), alg = cb_find(item, "alg");
        if (!type.type || !alg.type) return MISSING_PARAM;
        if (type.type != CB_TEXT || alg.type != CB_INT) return UNEXPECTED_TYPE;
        if (cb_eq(type, "public-key") && alg.i == -7) supported = true;
    }
    return supported ? OK : UNSUPPORTED_ALG;
}

typedef struct {
    cb_val client, rp, list, auth, protocol;
    uint8_t rp_hash[32];
    bool up;
} request_params;

static uint8_t validate_protocol(cb_val auth, cb_val protocol) {
    if (!auth.type) return PIN_REQUIRED;
    if (auth.type != CB_BYTES) return UNEXPECTED_TYPE;
    if (!protocol.type) return MISSING_PARAM;
    if (protocol.type != CB_INT) return UNEXPECTED_TYPE;
    if (protocol.i != 1 && protocol.i != 2) return INVALID_PARAM;
    return OK;
}

static uint8_t parameters(cb_val root, bool make, request_params *r) {
    r->auth = cb_get(root, make ? 8 : 6);
    r->protocol = cb_get(root, make ? 9 : 7);
    if (r->auth.type == CB_BYTES && !r->auth.n) {
        // CTAP 2.0 authenticator-selection gesture, never an authorization.
        uint8_t status = pk_presence();
        return status ? status : vault_has_pin() ? PIN_INVALID : PIN_NOT_SET;
    }
    if (r->auth.type) {
        uint8_t status = validate_protocol(r->auth, r->protocol);
        if (status) return status;
    }
    r->client = cb_get(root, make ? 1 : 2);
    r->rp = cb_get(root, make ? 2 : 1);
    if (make && r->rp.type) {
        if (r->rp.type != CB_MAP) return UNEXPECTED_TYPE;
        r->rp = cb_find(r->rp, "id");
    }
    if (!r->client.type || !r->rp.type) return MISSING_PARAM;
    if (r->client.type != CB_BYTES || r->rp.type != CB_TEXT) return UNEXPECTED_TYPE;
    if (r->client.n != 32 || !r->rp.n ||
        r->rp.n >= sizeof(((pk_credential *)0)->rp_id)) return INVALID_LENGTH;
    if (memchr(r->rp.p, 0, r->rp.n)) return INVALID_PARAM;
    if (make) {
        uint8_t status = check_algorithms(cb_get(root, 4));
        if (status) return status;
        if (cb_get(root, 10).type) return INVALID_PARAM; // no enterprise attestation
    }
    cb_val ext = cb_get(root, make ? 6 : 4), opts = cb_get(root, make ? 7 : 5);
    if ((ext.type && ext.type != CB_MAP) || (opts.type && opts.type != CB_MAP))
        return UNEXPECTED_TYPE;
    cb_val up = cb_find(opts, "up"), uv = cb_find(opts, "uv"), rk = cb_find(opts, "rk");
    if ((up.type && up.type != CB_BOOL) || (uv.type && uv.type != CB_BOOL) ||
        (rk.type && rk.type != CB_BOOL)) return UNEXPECTED_TYPE;
    r->up = !up.type || up.i;
    if ((make && !r->up) || (uv.i && !r->auth.type)) return INVALID_OPTION;
    if (make ? !rk.i : rk.type != CB_NONE) return UNSUPPORTED_OPTION;
    r->list = cb_get(root, make ? 5 : 3);
    if (r->list.type && r->list.type != CB_ARRAY) return UNEXPECTED_TYPE;
    if (r->list.n > MAX_LIST) return LIMIT;
    for (size_t i = 0; i < r->list.n; i++) {
        const uint8_t *id;
        uint8_t status = read_descriptor(cb_at(r->list, i), &id);
        if (status) return status;
    }
    if (!pk_sha256(r->rp.p, r->rp.n, r->rp_hash)) return FAILURE;
    if (!r->up && !r->auth.type) return OK;
    if (!vault_has_pin() || !r->auth.type) return PIN_REQUIRED;
    return pk_pin_auth((int)r->protocol.i, r->auth.p, r->auth.n,
                       r->client.p, 32, make ? PK_PERM_MC : PK_PERM_GA, r->rp_hash, true);
}

// Global identifiers are random. Always check the RP before using an ID for an assertion.
static int find_id(const uint8_t *id, const uint8_t *rp) {
    if (!id) return -1;
    for (size_t i = 0; i < vault_count(); i++) {
        const pk_credential *c = vault_get(i);
        if (c && pk_equal(c->id, id, PK_ID_LEN) && (!rp || pk_equal(c->rp_hash, rp, 32)))
            return (int)i;
    }
    return -1;
}

static int find_listed(const request_params *r) {
    for (size_t i = 0; i < r->list.n; i++) {
        const uint8_t *id;
        if (read_descriptor(cb_at(r->list, i), &id) != OK) return -1;
        int index = find_id(id, r->rp_hash);
        if (index >= 0) return index;
    }
    return -1;
}

static uint8_t confirm(void) {
    uint8_t status = pk_presence();
    if (status) return status;
    if (!pk_poll()) return CANCEL;
    return vault_unlocked() ? OK : AUTH_INVALID;
}

// WebAuthn permits an unsupported signature counter to stay zero. No per-use flash write.
static size_t auth_data(uint8_t *buf, const uint8_t *rp_hash, uint8_t flags) {
    memcpy(buf, rp_hash, 32);
    buf[32] = flags;
    memset(buf + 33, 0, 4);
    return AUTH_LEN;
}

// Both packed self-attestation and an assertion sign authData || clientDataHash.
static bool sign_auth(const pk_credential *c, uint8_t *auth, size_t n, const uint8_t *client,
                      uint8_t sig[80], size_t *sig_len) {
    uint8_t hash[32];
    memcpy(auth + n, client, 32);
    return pk_sha256(auth, n + 32, hash) && pk_sign(c->priv, hash, sig, sig_len);
}

static uint8_t create_credential(cb_val root, const request_params *r, cb_writer *w,
                                 pk_credential *c) {
    uint8_t status = read_user(cb_get(root, 3), c, false);
    if (status) return status;
    bool excluded = find_listed(r) >= 0;
    status = confirm();
    if (status) return status;
    pk_pin_used();
    if (excluded) return EXCLUDED;
    if (vault_count() >= PK_MAX_CREDS) {
        bool replacing = false;
        for (size_t i = 0; i < vault_count(); i++) {
            const pk_credential *old = vault_get(i);
            if (old && pk_equal(old->rp_hash, r->rp_hash, 32) &&
                old->user_len == c->user_len && pk_equal(old->user_id, c->user_id, c->user_len))
                replacing = true;
        }
        if (!replacing) return FULL;
    }
    memcpy(c->rp_hash, r->rp_hash, 32);
    memcpy(c->rp_id, r->rp.p, r->rp.n);
    if (!pk_random(c->id, PK_ID_LEN) || find_id(c->id, NULL) >= 0 ||
        !pk_keypair(c->priv, c->pub)) return FAILURE;
    if (!pk_poll()) return CANCEL;
    uint8_t auth[AUTH_LEN + 18 + PK_ID_LEN + 96 + 32], sig[80];
    size_t n = auth_data(auth, c->rp_hash, FLAG_UP | FLAG_UV | FLAG_AT), sig_len = 0;
    memcpy(auth + n, pk_aaguid, sizeof(pk_aaguid)); n += sizeof(pk_aaguid);
    auth[n++] = 0;
    auth[n++] = PK_ID_LEN;
    memcpy(auth + n, c->id, PK_ID_LEN); n += PK_ID_LEN;
    cb_writer cose = cb_init(auth + n, sizeof(auth) - n - 32);
    public_key(&cose, c->pub);
    if (!cose.ok) return FAILURE;
    n += cose.len;
    if (!sign_auth(c, auth, n, r->client.p, sig, &sig_len)) return FAILURE;
    cb_map(w, 3);
    cb_int(w, 1); cb_text(w, "packed");
    cb_int(w, 2); cb_bytes(w, auth, n);
    cb_int(w, 3); cb_map(w, 2);
    cb_text(w, "alg"); cb_int(w, -7);
    cb_text(w, "sig"); cb_bytes(w, sig, sig_len);
    if (!w->ok || !vault_unlocked()) return FAILURE;
    if (!pk_poll()) return CANCEL;
    return vault_put(c) ? OK : FAILURE;
}

static uint8_t make(cb_val root, cb_writer *w) {
    request_params r;
    uint8_t status = parameters(root, true, &r);
    if (status) return status;
    pk_credential c = {0};
    status = create_credential(root, &r, w, &c);
    pk_wipe(&c, sizeof(c));
    pk_pin_finish();
    return status;
}

// CTAP 2.2 §7.2.3 permits a deliberately unusable ES256 placeholder for
// preflight. Only match the caller's exact credential ID and RP. Do not query
// decrypted records, reveal a user handle, or invoke the signing function.
static uint8_t preflight(const request_params *r, cb_writer *w) {
    static const uint8_t placeholder[] = {0x30, 6, 2, 1, 1, 2, 1, 1};
    for (size_t i = 0; i < r->list.n; i++) {
        const uint8_t *id;
        if (read_descriptor(cb_at(r->list, i), &id) != OK) return INVALID_CBOR;
        if (id && vault_probe(r->rp_hash, id)) {
            uint8_t auth[AUTH_LEN];
            auth_data(auth, r->rp_hash, 0);
            cb_map(w, 3);
            cb_int(w, 1); descriptor(w, id);
            cb_int(w, 2); cb_bytes(w, auth, sizeof(auth));
            cb_int(w, 3); cb_bytes(w, placeholder, sizeof(placeholder));
            return OK;
        }
    }
    return NO_CREDS;
}

static void start_sequence(unsigned kind) {
    seq.kind = kind;
    seq.channel = pk_channel();
    seq.last = pk_now();
}

static uint8_t send_assertion(cb_writer *w) {
    if (seq.kind != SEQ_ASSERTIONS || seq.next >= seq.count || !vault_unlocked())
        return NOT_ALLOWED;
    const pk_credential *c = vault_get(seq.indices[seq.next]);
    if (!c) return NOT_ALLOWED;
    uint8_t auth[AUTH_LEN + 32], sig[80];
    size_t sig_len = 0;
    auth_data(auth, c->rp_hash, FLAG_UP | FLAG_UV);
    if (!sign_auth(c, auth, AUTH_LEN, seq.client, sig, &sig_len)) return FAILURE;
    if (!pk_poll() || seq.kind != SEQ_ASSERTIONS || !vault_unlocked()) return CANCEL;
    bool count = seq.count > 1 && seq.next == 0;
    cb_map(w, count ? 5 : 4);
    cb_int(w, 1); descriptor(w, c->id);
    cb_int(w, 2); cb_bytes(w, auth, AUTH_LEN);
    cb_int(w, 3); cb_bytes(w, sig, sig_len);
    cb_int(w, 4); user_entity(w, c, seq.count > 1);
    if (count) { cb_int(w, 5); cb_int(w, (int64_t)seq.count); }
    seq.last = pk_now();
    if (++seq.next == seq.count) pk_ctap_invalidate_sequence();
    return OK;
}

static uint8_t get_assertion(cb_val root, cb_writer *w) {
    request_params r;
    uint8_t status = parameters(root, false, &r);
    if (status) return status;
    if (!r.up) return preflight(&r, w);
    if (r.list.n) {
        int i = find_listed(&r);
        if (i >= 0) seq.indices[seq.count++] = (uint8_t)i;
    } else {
        for (size_t i = vault_count(); i > 0; i--) {
            const pk_credential *c = vault_get(i - 1);
            if (c && pk_equal(c->rp_hash, r.rp_hash, 32))
                seq.indices[seq.count++] = (uint8_t)(i - 1);
        }
    }
    if (!seq.count) return NO_CREDS;
    status = confirm();
    if (status) return status;
    pk_pin_used();
    memcpy(seq.client, r.client.p, 32);
    start_sequence(SEQ_ASSERTIONS);
    return send_assertion(w);
}

static uint8_t send_management_item(unsigned kind, cb_writer *w) {
    if (seq.kind != kind || seq.next >= seq.count || !vault_unlocked())
        return NOT_ALLOWED;
    const pk_credential *c = vault_get(seq.indices[seq.next]);
    if (!c) return NOT_ALLOWED;
    bool first = seq.next == 0;
    if (kind == SEQ_RPS) {
        cb_map(w, first ? 3 : 2);
        cb_int(w, 3); cb_map(w, 1);
        cb_text(w, "id"); cb_text(w, c->rp_id);
        cb_int(w, 4); cb_bytes(w, c->rp_hash, 32);
        if (first) { cb_int(w, 5); cb_int(w, (int64_t)seq.count); }
    } else {
        cb_map(w, first ? 4 : 3);
        cb_int(w, 6); user_entity(w, c, true);
        cb_int(w, 7); descriptor(w, c->id);
        cb_int(w, 8); public_key(w, c->pub);
        if (first) { cb_int(w, 9); cb_int(w, (int64_t)seq.count); }
    }
    seq.last = pk_now();
    if (++seq.next == seq.count) pk_ctap_invalidate_sequence();
    return OK;
}

static uint8_t enumerate(const uint8_t *rp, cb_writer *w) {
    for (size_t i = 0; i < vault_count(); i++) {
        const pk_credential *current = vault_get(i);
        if (!current) return FAILURE;
        if (rp) {
            if (!pk_equal(rp, current->rp_hash, 32)) continue;
        } else {
            bool duplicate = false;
            for (size_t j = 0; j < seq.count; j++) {
                const pk_credential *prev = vault_get(seq.indices[j]);
                if (!prev) return FAILURE;
                if (pk_equal(prev->rp_hash, current->rp_hash, 32)) duplicate = true;
            }
            if (duplicate) continue;
        }
        seq.indices[seq.count++] = (uint8_t)i;
    }
    if (!seq.count) return NO_CREDS;
    start_sequence(rp ? SEQ_KEYS : SEQ_RPS);
    return send_management_item(seq.kind, w);
}

static uint8_t change_credential(unsigned sub, cb_val params, int index) {
    if (index < 0) return NO_CREDS;
    const pk_credential *original = vault_get((size_t)index);
    if (!original) return NO_CREDS;
    if (sub == CM_DELETE) {
        uint8_t status = confirm();
        if (status) return status;
        return vault_delete((size_t)index) ? OK : FAILURE;
    }
    pk_credential updated = *original;
    uint8_t status = read_user(cb_get(params, 3), &updated, true);
    if (!status) status = confirm();
    if (!status && !vault_put(&updated)) status = FAILURE;
    pk_wipe(&updated, sizeof(updated));
    return status;
}

static uint8_t manage(cb_val root, cb_writer *w) {
    cb_val sub = cb_get(root, 1);
    if (!sub.type) return MISSING_PARAM;
    if (sub.type != CB_INT) return UNEXPECTED_TYPE;
    if (sub.i == CM_NEXT_RP || sub.i == CM_NEXT_KEY) {
        if (root.n != 1) return INVALID_PARAM;
        return send_management_item(sub.i == CM_NEXT_RP ? SEQ_RPS : SEQ_KEYS, w);
    }
    pk_ctap_invalidate_sequence();
    if (sub.i < CM_METADATA || sub.i > CM_UPDATE) return INVALID_SUBCOMMAND;
    cb_val params = cb_get(root, 2), protocol = cb_get(root, 3), auth = cb_get(root, 4);
    uint8_t status = validate_protocol(auth, protocol);
    if (status) return status;
    if (sub.i == CM_METADATA || sub.i == CM_RPS) {
        if (params.type) return INVALID_PARAM;
    } else {
        if (!params.type) return MISSING_PARAM;
        if (params.type != CB_MAP) return UNEXPECTED_TYPE;
    }
    int index = -1;
    const uint8_t *rp = NULL;
    if (sub.i == CM_KEYS) {
        cb_val hash = cb_get(params, 1);
        if (!hash.type) return MISSING_PARAM;
        if (hash.type != CB_BYTES) return UNEXPECTED_TYPE;
        if (hash.n != 32) return INVALID_LENGTH;
        rp = hash.p;
    } else if (sub.i == CM_DELETE || sub.i == CM_UPDATE) {
        const uint8_t *id;
        status = read_descriptor(cb_get(params, 2), &id);
        if (status) return status;
        index = find_id(id, NULL);
        const pk_credential *c = index >= 0 ? vault_get((size_t)index) : NULL;
        if (c) rp = c->rp_hash;
    }
    // The authenticator verifies the exact (already canonical) subcommand
    // parameters. Reuse the independent reply buffer for this short-lived MAC input.
    if (params.len >= w->cap) return TOO_LARGE;
    w->buf[0] = (uint8_t)sub.i;
    if (params.len) memcpy(w->buf + 1, params.raw, params.len);
    status = pk_pin_auth((int)protocol.i, auth.p, auth.n, w->buf, 1 + params.len,
                         PK_PERM_CM, rp, false);
    pk_wipe(w->buf, 1 + params.len);
    if (status) return status;
    if (sub.i == CM_METADATA) {
        size_t used = vault_count();
        cb_map(w, 2);
        cb_int(w, 1); cb_int(w, (int64_t)used);
        cb_int(w, 2); cb_int(w, (int64_t)(PK_MAX_CREDS - used));
        return OK;
    }
    if (sub.i == CM_RPS || sub.i == CM_KEYS) return enumerate(rp, w);
    return change_credential((unsigned)sub.i, params, index);
}

static uint8_t reset(void) {
    if (reset_window_closed) return NOT_ALLOWED;
    uint8_t status = pk_presence();
    if (status) return status;
    if (!pk_poll()) return CANCEL;
    reset_window_closed = true;
    bool erased = vault_reset();
    pk_ctap_clear();
    return erased ? OK : FAILURE;
}

static uint8_t dispatch(const uint8_t *input, size_t n, cb_writer *w) {
    if (!input || !n) return INVALID_LENGTH;
    if (n > PK_MAX_MSG) return TOO_LARGE;
    uint8_t cmd = *input++;
    n--;
    if ((cmd != CMD_NEXT && cmd != CMD_MANAGE) || seq.channel != pk_channel())
        pk_ctap_invalidate_sequence();
    // Let clients discover and reset a device with unreadable flash. Nothing
    // that uses credentials or the PIN can run while the vault is unhealthy.
    if (cmd == CMD_INFO) {
        if (n) return INVALID_LENGTH;
        get_info(w);
        return OK;
    }
    if (cmd == CMD_RESET) return n ? INVALID_LENGTH : reset();
    if (!vault_ready()) return FAILURE;
    switch (cmd) {
        case CMD_PIN:
            return pk_pin_command(input, n, w->buf, &w->len);
        case CMD_NEXT:
            return n ? INVALID_LENGTH : send_assertion(w);
        case CMD_SELECT:
            return n ? INVALID_LENGTH : pk_presence();
        case CMD_MAKE:
        case CMD_GET:
        case CMD_MANAGE: {
            cb_val root;
            if (!cb_parse(input, n, &root)) return INVALID_CBOR;
            if (root.type != CB_MAP) return UNEXPECTED_TYPE;
            if (cmd == CMD_MAKE) return make(root, w);
            if (cmd == CMD_GET) return get_assertion(root, w);
            return manage(root, w);
        }
        default:
            return INVALID_COMMAND;
    }
}

size_t pk_ctap(const uint8_t *request, size_t len, uint8_t *response) {
    pk_pin_tick();
    cb_writer w = cb_init(response + 1, PK_MAX_MSG - 1);
    uint8_t status = dispatch(request, len, &w);
    if (!w.ok || w.len > w.cap) status = FAILURE;
    if (status) {
        pk_ctap_invalidate_sequence();
        pk_wipe(w.buf, w.cap);
        w.len = 0;
    }
    response[0] = status;
    return 1 + w.len;
}
