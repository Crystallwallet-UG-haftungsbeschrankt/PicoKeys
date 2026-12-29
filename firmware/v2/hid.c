// SPDX-License-Identifier: AGPL-3.0-only
// CTAP 2.2 section 11.2. The transport owns its buffers, including during
// synchronous user-presence and storage operations which pump USB events.
#include "pk.h"
#include "hid.h"

enum {
    PING = 0x81, INIT = 0x86, WINK = 0x88, CBOR = 0x90,
    CANCEL = 0x91, KEEPALIVE = 0xbb, HID_ERROR = 0xbf
};
enum {
    BAD_CMD = 1, BAD_LEN = 3, BAD_SEQ = 4, TIMEOUT = 5, BUSY = 6,
    BAD_CID = 11, OTHER = 0x7f
};
enum {
    CHANNEL_TIMEOUT_MS = 500, SEND_TIMEOUT_MS = 2000, KEEPALIVE_MS = 75,
    WINK_MS = 900, ERROR_QUEUE = 4, CTAP_CANCELLED = 0x2d
};
_Static_assert(PK_MAX_MSG >= 17 && PK_MAX_MSG <= PK_HID_LIMIT, "CTAP message size");

typedef enum { IDLE, RECEIVING, READY, RUNNING, RESPONDING } state;
static struct {
    state phase;
    uint32_t cid, last_cid, ctap_cid, changed, last_keepalive, wink_start;
    uint8_t cmd, seq, keepalive, last_status;
    bool cancelled, disconnected, resync, wink, invalidate;
    uint8_t nonce[8];
    size_t size, offset;
    // PING may use the full HID framing capacity. CBOR is limited to getInfo.maxMsgSize.
    uint8_t request[PK_HID_LIMIT], reply[PK_MAX_MSG];
    struct { uint32_t cid; uint8_t code; } errors[ERROR_QUEUE];
    unsigned first, count;
} h;

uint32_t pk_channel(void) { return h.cid; }
bool pk_hid_idle(void) { return h.phase == IDLE; }

bool pk_hid_winking(uint32_t now) {
    if (h.wink && now - h.wink_start >= WINK_MS) h.wink = false;
    return h.wink;
}

static void finish(void) {
    pk_wipe(h.request, sizeof h.request);
    pk_wipe(h.reply, sizeof h.reply);
    h.phase = IDLE;
    h.cid = 0;
    h.size = h.offset = 0;
    h.keepalive = h.last_status = 0;
    h.cancelled = h.resync = false;
}

void pk_hid_reset(void) {
    // An in-flight command may still hold pointers into request and reply.
    // Defer all cleanup until it unwinds. Do not revive it after a bus reset.
    if (h.phase == RUNNING) {
        h.cancelled = h.disconnected = true;
        return;
    }
    pk_wipe(&h, sizeof h);
}

static void error(uint32_t cid, uint8_t code) {
    // Backpressure on endpoint IN must not overwrite an active response or
    // cause unbounded allocations when the host only writes to endpoint OUT.
    if (h.count == ERROR_QUEUE) return;
    unsigned at = (h.first + h.count++) % ERROR_QUEUE;
    h.errors[at].cid = cid;
    h.errors[at].code = code;
}

static void expire(uint32_t now) {
    if (h.phase == RECEIVING && now - h.changed >= CHANNEL_TIMEOUT_MS) {
        error(h.cid, TIMEOUT);
        finish();
    } else if (h.phase == RESPONDING && now - h.changed >= SEND_TIMEOUT_MS) {
        h.invalidate = true;
        finish();
    }
}

static void put32(uint8_t *p, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(value >> (24u - 8u * i));
}

static void respond(size_t n, uint32_t now) {
    h.size = n;
    h.offset = h.seq = h.keepalive = 0;
    h.changed = now;
    h.phase = RESPONDING;
}

static void init_reply(uint32_t cid, const uint8_t *nonce, uint32_t now) {
    // CIDs are routing identifiers, never authorization. Allocate monotonically
    // and validate the entire allocated interval instead of evicting old clients.
    if (cid == UINT32_MAX && h.last_cid == UINT32_MAX - 1u) {
        error(cid, OTHER);
        return;
    }
    h.cid = cid;
    h.cmd = INIT;
    memcpy(h.reply, nonce, 8);
    put32(h.reply + 8, cid == UINT32_MAX ? ++h.last_cid : cid);
    h.reply[12] = 2;  // HID protocol
    h.reply[13] = 2;  // PicoKeys 2.0.0
    h.reply[14] = h.reply[15] = 0;
    h.reply[16] = 0x0d;  // WINK, CBOR, no CTAPHID_MSG
    respond(17, now);
}

static void append(const uint8_t *src, size_t capacity, uint32_t now) {
    size_t n = h.size - h.offset;
    if (n > capacity) n = capacity;
    memcpy(h.request + h.offset, src, n);
    h.offset += n;
    h.changed = now;
    h.phase = h.offset == h.size ? READY : RECEIVING;
}

void pk_hid_receive(const uint8_t *p, size_t len, uint32_t now) {
    if (h.disconnected || !p || len != PK_HID_FRAME) return;
    expire(now);
    uint32_t cid = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16)
                 | ((uint32_t)p[2] << 8) | p[3];
    uint8_t cmd = p[4];
    if (!(cmd & 0x80)) {
        if (h.phase != RECEIVING || cid != h.cid) return;
        if (cmd != h.seq++) {
            error(cid, BAD_SEQ);
            finish();
        } else {
            append(p + 5, 59, now);
        }
        return;
    }

    size_t n = ((size_t)p[5] << 8) | p[6];
    if (cmd == CANCEL) {
        // CANCEL has no response of its own. It applies only to a complete
        // CTAPHID_CBOR request currently pending on the *same* channel.
        if (!n && cid == h.cid && h.cmd == CBOR &&
            (h.phase == READY || h.phase == RUNNING)) h.cancelled = true;
        return;
    }
    if (!cid || (cid > h.last_cid && !(cid == UINT32_MAX && cmd == INIT))) {
        error(cid, BAD_CID);
        return;
    }
    if (h.phase != IDLE && h.cid != cid) {
        error(cid, BUSY);
        return;
    }
    if (cmd == INIT) {
        if (n != 8) {
            error(cid, BAD_LEN);
            return;
        }
        if (h.phase == RUNNING) {
            memcpy(h.nonce, p + 7, sizeof h.nonce);
            h.resync = h.cancelled = true;
            return;
        }
        if (h.phase != IDLE) finish();
        h.invalidate = true;
        init_reply(cid, p + 7, now);
        return;
    }
    if (h.phase == RECEIVING) {
        error(cid, BAD_SEQ);
        finish();
        return;
    }
    if (h.phase != IDLE) {
        error(cid, BUSY);
        return;
    }
    if (cmd != CBOR && cmd != PING && cmd != WINK) {
        error(cid, BAD_CMD);
        return;
    }
    if (n > PK_HID_LIMIT || (cmd == CBOR && (!n || n > PK_MAX_MSG)) || (cmd == WINK && n)) {
        error(cid, BAD_LEN);
        return;
    }
    h.cmd = cmd;
    h.cid = cid;
    h.size = n;
    h.offset = h.seq = 0;
    append(p + 7, 57, now);
}

bool pk_hid_poll(uint32_t now, bool waiting_for_touch) {
    expire(now);
    if (h.cancelled) return false;
    if (h.phase == RUNNING) {
        uint8_t status = waiting_for_touch ? 2 : 1;
        if (status != h.last_status || now - h.last_keepalive >= KEEPALIVE_MS) {
            h.keepalive = h.last_status = status;
            h.last_keepalive = now;
        }
    }
    return true;
}

void pk_hid_process(uint32_t now) {
    if (h.phase == RUNNING) return;
    if (h.invalidate || (h.phase == READY && h.ctap_cid &&
                        (h.ctap_cid != h.cid || h.cmd != CBOR))) {
        pk_ctap_invalidate_sequence();
        h.ctap_cid = 0;
        h.invalidate = false;
    }
    if (h.phase != READY) return;
    if (h.cmd == PING) {
        respond(h.size, now);
        return;
    }
    if (h.cmd == WINK) {
        h.wink_start = now;
        h.wink = true;
        respond(0, now);
        return;
    }

    h.phase = RUNNING;
    h.ctap_cid = h.cid;
    size_t n = h.cancelled ? 0 : pk_ctap(h.request, h.size, h.reply);
    now = pk_now();
    pk_wipe(h.request, h.size);
    if (h.disconnected) {
        pk_wipe(&h, sizeof h);
    } else if (h.resync) {
        uint32_t cid = h.cid;
        finish();
        h.invalidate = true;
        init_reply(cid, h.nonce, now);
    } else {
        if (h.cancelled || n == 0 || n > PK_MAX_MSG) {
            h.invalidate = true;
            pk_wipe(h.reply, sizeof h.reply);
            h.reply[0] = h.cancelled ? CTAP_CANCELLED : OTHER;
            n = 1;
        }
        respond(n, now);
    }
}

bool pk_hid_peek(uint8_t out[PK_HID_FRAME]) {
    if (h.disconnected) return false;
    memset(out, 0, PK_HID_FRAME);
    if (h.count) {
        put32(out, h.errors[h.first].cid);
        out[4] = HID_ERROR;
        out[6] = 1;
        out[7] = h.errors[h.first].code;
        return true;
    }
    put32(out, h.cid);
    if (h.phase == RUNNING && h.keepalive && !h.cancelled) {
        out[4] = KEEPALIVE;
        out[6] = 1;
        out[7] = h.keepalive;
        return true;
    }
    if (h.phase != RESPONDING) return false;
    size_t header = h.offset ? 5 : 7;
    if (h.offset) {
        out[4] = h.seq;
    } else {
        out[4] = h.cmd;
        out[5] = (uint8_t)(h.size >> 8);
        out[6] = (uint8_t)h.size;
    }
    size_t n = h.size - h.offset;
    if (n > PK_HID_FRAME - header) n = PK_HID_FRAME - header;
    const uint8_t *src = h.cmd == PING ? h.request : h.reply;
    memcpy(out + header, src + h.offset, n);
    return true;
}

void pk_hid_sent(uint32_t now) {
    if (h.count) {
        h.first = (h.first + 1) % ERROR_QUEUE;
        --h.count;
    } else if (h.phase == RUNNING) {
        h.keepalive = 0;
    } else if (h.phase == RESPONDING) {
        if (h.offset) ++h.seq;
        h.offset += h.offset ? 59 : 57;
        h.changed = now;
        if (h.offset >= h.size) finish();
    }
}
