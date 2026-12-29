// SPDX-License-Identifier: AGPL-3.0-only
// CTAP 2.1 §6.5. No PIN text or plaintext token crosses the transport boundary.
#include "pk.h"
#include "cbor.h"

enum {
    BAD_PARAM = 0x02, BAD_TYPE = 0x11, BAD_CBOR = 0x12, MISSING = 0x14,
    NOT_ALLOWED = 0x30, WRONG = 0x31, BLOCKED = 0x32, AUTH = 0x33,
    POWER_CYCLE = 0x34, UNSET = 0x35, POLICY = 0x37, EXPIRED = 0x38,
    BAD_SUB = 0x3e, PERMISSION = 0x40, INTERNAL = 0x7f
};
enum { RETRIES=1, AGREEMENT=2, SET=3, CHANGE=4, LEGACY=5, SCOPED=9 };
enum { FIRST_USE_MS=30000, ABSOLUTE_MS=120000, NEXT_MS=30000 };
static struct {
    uint8_t priv[32], pub[64];
    bool valid;
    uint32_t started;
} agreement;
static struct {
    uint8_t secret[32], rp[32], protocol, permissions;
    bool active, bound, used, consumed;
    uint32_t issued, consumed_at;
} token;
static unsigned consecutive_failures;

static void logout(void) {
    pk_wipe(&token, sizeof token);
    vault_lock();
}

void pk_pin_clear(void) {
    logout();
    pk_wipe(&agreement, sizeof agreement);
    // A logical USB resync must never undo the three-attempt power-cycle block.
    if (vault_ready() && !vault_has_pin()) consecutive_failures = 0;
}

void pk_pin_tick(void) {
    uint32_t now = pk_now();
    pk_ctap_tick();
    if (agreement.valid && now - agreement.started >= ABSOLUTE_MS)
        pk_wipe(&agreement, sizeof agreement);
    if (token.active && (now-token.issued >= ABSOLUTE_MS ||
        (!token.used && now-token.issued >= FIRST_USE_MS) ||
        (token.consumed && now-token.consumed_at >= NEXT_MS))) {
        logout();
        pk_ctap_invalidate_sequence();
    }
}

bool pk_pin_blocked(void) { return consecutive_failures >= 3; }

static bool authentic(int v, const uint8_t key[32], const uint8_t *msg,
                      size_t n, const uint8_t *mac, size_t m) {
    uint8_t hash[32];
    bool ok = mac && m == (v == 1 ? 16u : 32u) &&
              pk_hmac(key, msg, n, hash) && pk_equal(mac, hash, m);
    pk_wipe(hash, sizeof hash);
    return ok;
}

uint8_t pk_pin_auth(int protocol, const uint8_t *auth, size_t auth_len,
                    const uint8_t *msg, size_t msg_len, int permission,
                    const uint8_t *rp_hash, bool bind) {
    pk_pin_tick();
    if (!token.active || !vault_unlocked() || token.consumed) return EXPIRED;
    if (token.protocol != protocol ||
        !authentic(protocol, token.secret, msg, msg_len, auth, auth_len))
        return AUTH;
    if (!permission || (token.permissions & permission) != permission ||
        (token.bound && (!rp_hash || !pk_equal(rp_hash, token.rp, 32))))
        return AUTH;
    if (bind && !token.bound) {
        if (!rp_hash) return AUTH;
        memcpy(token.rp, rp_hash, 32);
        token.bound = true;
    }
    token.used = true;
    return 0;
}

void pk_pin_used(void) {
    // No repeated authorization with this token. Already-authorized enumeration
    // of further assertions can continue briefly without a second PIN exchange.
    pk_wipe(token.secret, sizeof token.secret);
    token.permissions = 0;
    token.consumed = true;
    token.consumed_at = pk_now();
}

void pk_pin_finish(void) {
    if (token.consumed) logout();
}

static bool integer(cb_val v, int value) { return v.type == CB_INT && v.i == value; }

static uint8_t key_agreement(cb_writer *w) {
    if (!agreement.valid) {
        if (!pk_keypair(agreement.priv, agreement.pub)) return INTERNAL;
        agreement.started = pk_now();
        agreement.valid = true;
    }
    cb_map(w,1);
    cb_int(w,1); cb_map(w,5);
    cb_int(w,1);  cb_int(w,2);      // EC2
    cb_int(w,3);  cb_int(w,-25);    // ECDH-ES + HKDF-256
    cb_int(w,-1); cb_int(w,1);      // P-256
    cb_int(w,-2); cb_bytes(w,agreement.pub,32);
    cb_int(w,-3); cb_bytes(w,agreement.pub+32,32);
    return w->ok ? 0 : INTERNAL;
}

typedef struct {
    uint8_t aes[32], mac[32], z[32], old[16], padded[64], digest[32];
    uint8_t encrypted[48], transcript[112], rp[32];
} pin_work;

static uint8_t shared(cb_val peer, int v, pin_work *s) {
    if (!agreement.valid) return AUTH;
    if (peer.type != CB_MAP) return BAD_TYPE;
    cb_val x = cb_get(peer,-2), y = cb_get(peer,-3);
    if (!integer(cb_get(peer,1),2) || !integer(cb_get(peer,3),-25) ||
        !integer(cb_get(peer,-1),1) || x.type != CB_BYTES || x.n != 32 ||
        y.type != CB_BYTES || y.n != 32) return BAD_PARAM;
    uint8_t xy[64];
    memcpy(xy,x.p,32);
    memcpy(xy+32,y.p,32);
    if (!pk_ecdh(agreement.priv, xy, s->z)) return BAD_PARAM;
    if (v == 1) {
        if (!pk_sha256(s->z,32,s->aes)) return INTERNAL;
        memcpy(s->mac,s->aes,32);
    } else if (!pk_hkdf(s->z,"CTAP2 HMAC key",s->mac) ||
               !pk_hkdf(s->z,"CTAP2 AES key",s->aes)) return INTERNAL;
    return 0;
}

static const uint8_t zero_iv[16];
static bool decrypt(int v, const uint8_t key[32], cb_val enc, uint8_t *dst, size_t n) {
    size_t skip = v==2 ? 16 : 0;
    return enc.type == CB_BYTES && enc.n == n + skip &&
           pk_cbc(false, key, skip ? enc.p : zero_iv, enc.p+skip, n, dst);
}

static uint8_t verify_hash(const uint8_t hash[16]) {
    uint8_t status = vault_unlock(hash);
    if (!status) {
        consecutive_failures = 0;
    } else if (status == WRONG || status == BLOCKED) {
        pk_pin_clear();  // require a new key agreement after any mismatch
        if (++consecutive_failures >= 3 && status != BLOCKED) return POWER_CYCLE;
    }
    return status;
}

static uint8_t exchange(cb_val map, int cmd, int v, cb_writer *w, pin_work *s) {
    cb_val peer=cb_get(map,3), mac=cb_get(map,4), new_pin=cb_get(map,5);
    cb_val old=cb_get(map,6), permissions=cb_get(map,9), rp=cb_get(map,10);
    size_t prefix = v==2 ? 16 : 0;
    unsigned allowed = PK_PERM_MC | PK_PERM_GA;
    bool setting = cmd==SET || cmd==CHANGE;
    if (cmd==SET && vault_has_pin()) return AUTH;
    if (cmd!=SET && !vault_has_pin()) return UNSET;
    if (cmd!=SET && !vault_retries()) return BLOCKED;
    if (pk_pin_blocked()) return POWER_CYCLE;
    if (!peer.type || (setting && (!new_pin.type || !mac.type)) ||
        (cmd!=SET && !old.type)) return MISSING;
    if (cmd!=SET && (old.type!=CB_BYTES || old.n!=prefix+16)) return BAD_PARAM;
    if (setting && (mac.type!=CB_BYTES || new_pin.type!=CB_BYTES ||
                    new_pin.n!=prefix+64)) return BAD_PARAM;
    if (cmd == SCOPED) {
        if (!permissions.type) return MISSING;
        if (permissions.type!=CB_INT || permissions.i<=0 || permissions.i>255) return BAD_PARAM;
        allowed = (unsigned)permissions.i;
        if (allowed & ~(PK_PERM_MC|PK_PERM_GA|PK_PERM_CM)) return PERMISSION;
        if ((allowed & (PK_PERM_MC|PK_PERM_GA)) && !rp.type) return MISSING;
        if (rp.type) {
            if (rp.type!=CB_TEXT || !rp.n || rp.n>253 || memchr(rp.p,0,rp.n)) return BAD_PARAM;
            if (!pk_sha256(rp.p,rp.n,s->rp)) return INTERNAL;
        }
    } else if (permissions.type || rp.type) return BAD_PARAM;

    uint8_t error = shared(peer,v,s);
    if (error) return error;
    if (setting) {
        size_t n = new_pin.n;
        memcpy(s->transcript,new_pin.p,n);
        if (cmd == CHANGE) {
            memcpy(s->transcript+n,old.p,old.n);
            n += old.n;
        }
        if (!authentic(v,s->mac,s->transcript,n,mac.p,mac.n)) return AUTH;
    }
    if (!pk_poll()) return 0x2d;
    if (cmd!=SET) {
        if (!decrypt(v,s->aes,old,s->old,16)) return AUTH;
        error = verify_hash(s->old);
        if (error) return error;
    }
    if (setting) {
        if (!decrypt(v,s->aes,new_pin,s->padded,64)) return AUTH;
        size_t n=64, chars=0;
        while (n && !s->padded[n-1]) --n;
        if (n>63 || memchr(s->padded,0,n) || !cb_utf8(s->padded,n,&chars) ||
            chars<PK_MIN_PIN) return POLICY;
        if (!pk_sha256(s->padded,n,s->digest)) return INTERNAL;
        if (cmd==CHANGE && pk_equal(s->digest,s->old,16)) return POLICY;
        if (!pk_poll()) return 0x2d;
        if (!vault_set_pin(s->digest)) return INTERNAL;
        pk_pin_clear();
        return 0;
    }
    if (!vault_unlocked() || !pk_random(token.secret,32) ||
        (prefix && !pk_random(s->encrypted,16)) ||
        !pk_cbc(true,s->aes,prefix ? s->encrypted : zero_iv,
                token.secret,32,s->encrypted+prefix)) return INTERNAL;
    cb_map(w,1); cb_int(w,2); cb_bytes(w,s->encrypted,32+prefix);
    if (!w->ok) return INTERNAL;
    token.active = true;
    token.permissions = (uint8_t)allowed;
    token.protocol = (uint8_t)v;
    token.bound = rp.type != CB_NONE;
    if (token.bound) memcpy(token.rp,s->rp,32);
    token.issued = pk_now();
    return 0;
}

uint8_t pk_pin_command(const uint8_t *in, size_t len, uint8_t *out, size_t *out_len) {
    *out_len=0;
    pk_pin_tick();
    if (!vault_ready()) return INTERNAL;
    cb_val map;
    if (!cb_parse(in,len,&map)) return BAD_CBOR;
    if (map.type!=CB_MAP) return BAD_TYPE;
    cb_val sub=cb_get(map,2), version=cb_get(map,1);
    if (!sub.type) return MISSING;
    if (sub.type!=CB_INT) return BAD_TYPE;
    if (sub.i<1 || sub.i>9) return BAD_SUB;
    int cmd=(int)sub.i;
    cb_writer w=cb_init(out,PK_MAX_MSG-1);
    uint8_t status=0;
    if (cmd==RETRIES) {
        cb_map(&w,2);
        cb_int(&w,3); cb_int(&w,vault_retries());
        cb_int(&w,4); cb_bool(&w,pk_pin_blocked());
    } else {
        if (!version.type) return MISSING;
        if (!integer(version,1) && !integer(version,2)) return BAD_PARAM;
        if (cmd==AGREEMENT) {
            status=key_agreement(&w);
        } else if (cmd==SET || cmd==CHANGE || cmd==LEGACY || cmd==SCOPED) {
            logout();
            pin_work work={0};
            status=exchange(map,cmd,(int)version.i,&w,&work);
            pk_wipe(&work,sizeof work);
            if (status || !token.active) logout();
        } else return BAD_SUB;
    }
    if (!w.ok) return INTERNAL;
    if (!status) *out_len=w.len;
    return status;
}
