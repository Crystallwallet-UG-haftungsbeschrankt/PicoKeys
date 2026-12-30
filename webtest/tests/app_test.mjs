// SPDX-License-Identifier: AGPL-3.0-only
// Node-only UI doubles. No browser, persistent storage, USB or network.
import assert from "node:assert/strict";
import { createHash, generateKeyPairSync, randomBytes, sign } from "node:crypto";
import { test } from "node:test";

const origin = "http://localhost:8765";
const hash = data => createHash("sha256").update(data).digest();
const encode = data => Buffer.from(data).toString("base64url");
const buffer = data => Uint8Array.from(data).buffer;
const storageKey = "picokeys.webtest.v1";

function memoryStorage() {
  const entries = new Map([["other-app", "keep"]]);
  return {
    entries,
    getItem: key => entries.get(key) ?? null,
    setItem(key, value) { entries.set(key, String(value)); },
    removeItem(key) { entries.delete(key); }
  };
}

function element(textContent = "", en = "") {
  return {
    textContent, dataset: { en }, classList: { toggle() {} }, focus() {},
    addEventListener(event, handler) { this[event] = handler; }
  };
}

let pageNumber = 0;
async function page(t, credentials, options = {}) {
  const create = element("Passkey erstellen", "Create passkey");
  const nodes = { create, signin: element(), cancel: element(), status: element(), lang: element() };
  const document = {
    documentElement: { lang: "de" },
    querySelector: selector => nodes[selector.slice(1)] ??= element(),
    querySelectorAll: selector => selector === "[data-en]" ? [create] : []
  };
  const window = {
    crypto, isSecureContext: true,
    get localStorage() { return options.storage; },
    confirm: options.confirm ?? (() => false),
    addEventListener(event, handler) { nodes[event] = handler; },
    PublicKeyCredential: class {},
    AuthenticatorAttestationResponse: class {
      getPublicKey() {}
      getPublicKeyAlgorithm() {}
      getAuthenticatorData() {}
    }
  };
  Object.assign(globalThis, { document, location: new URL(origin), window });
  navigator.credentials = credentials;
  t.after(() => {
    delete globalThis.document;
    delete globalThis.location;
    delete globalThis.window;
    delete navigator.credentials;
  });
  await import("../app.js?page=" + ++pageNumber);
  return nodes;
}

// One ephemeral, in-memory ES256 credential. Sign with Node's native DER
// implementation and let the actual browser-side verification module check it.
function securityKey() {
  const id = randomBytes(32);
  const { publicKey, privateKey } = generateKeyPairSync("ec", { namedCurve: "prime256v1" });
  const spki = publicKey.export({ format: "der", type: "spki" });
  const { x, y } = publicKey.export({ format: "jwk" });
  const cose = Buffer.from([0xa5, 1, 2, 3, 0x26, 0x20, 1, 0x21, 0x58, 32,
    ...Buffer.from(x, "base64url"), 0x22, 0x58, 32, ...Buffer.from(y, "base64url")]);
  function credential(type, challenge, extra) {
    return {
      type: "public-key", authenticatorAttachment: "cross-platform", id: encode(id), rawId: buffer(id),
      response: {
        clientDataJSON: buffer(Buffer.from(JSON.stringify({ type, origin, challenge: encode(challenge) }))),
        ...extra
      }
    };
  }
  const header = flags => Buffer.from([...hash("localhost"), flags, 0, 0, 0, 0]);
  let user;
  return {
    id, spki,
    async create({ publicKey: options }) {
      user = options.user.id;
      return credential("webauthn.create", options.challenge, {
        getPublicKey: () => buffer(spki),
        getPublicKeyAlgorithm: () => -7,
        getAuthenticatorData: () => buffer([...header(0x45), ...new Uint8Array(16), 0, 32, ...id, ...cose]),
        getTransports: () => ["usb"]
      });
    },
    async get({ publicKey: options }) {
      const auth = header(5);
      const cred = credential("webauthn.get", options.challenge, {
        authenticatorData: buffer(auth), userHandle: buffer(user)
      });
      const signed = Buffer.concat([auth, hash(new Uint8Array(cred.response.clientDataJSON))]);
      cred.response.signature = buffer(sign("sha256", signed, privateKey));
      return cred;
    }
  };
}

test("unsupported browsers cannot start either ceremony", async t => {
  const ui = await page(t, undefined);
  assert.equal(ui.create.disabled, true);
  assert.equal(ui.signin.disabled, true);
  assert.ok(ui.status.textContent);
});

test("switching languages changes the UI without prompting the key", async t => {
  const key = securityKey();
  const create = t.mock.method(key, "create");
  const ui = await page(t, key);
  ui.lang.click();
  assert.equal(document.documentElement.lang, "en");
  assert.equal(ui.create.textContent, "Create passkey");
  ui.lang.click();
  assert.equal(document.documentElement.lang, "de");
  assert.equal(ui.create.textContent, "Passkey erstellen");
  assert.equal(create.mock.callCount(), 0);
});

test("cancel aborts a pending registration and enables retry", async t => {
  let pending;
  const ui = await page(t, {
    create({ signal }) {
      pending = signal;
      return new Promise((resolve, reject) => {
        signal.addEventListener("abort", () => reject(signal.reason), { once: true });
      });
    },
    get() { assert.fail("unexpected sign-in"); }
  });
  const operation = ui.create.click();
  assert.equal(ui.create.disabled, true);
  assert.equal(ui.signin.disabled, true);
  assert.equal(ui.cancel.hidden, false);
  ui.cancel.click();
  await operation;
  assert.equal(pending.aborted, true);
  assert.equal(ui.cancel.hidden, true);
  assert.equal(ui.create.disabled, false);
  assert.equal(ui.signin.disabled, true);
});

test("registration and verified sign-in use a resident USB passkey for localhost", async t => {
  const key = securityKey();
  const create = t.mock.method(key, "create");
  const get = t.mock.method(key, "get");
  const ui = await page(t, key);
  assert.equal(ui.create.disabled, false);
  assert.equal(ui.signin.disabled, true);
  await ui.create.click();
  const first = create.mock.calls[0].arguments[0].publicKey;
  assert.equal(first.rp.id, "localhost");
  assert.equal(first.challenge.byteLength, 32);
  assert.deepEqual(first.pubKeyCredParams, [{ type: "public-key", alg: -7 }]);
  assert.equal(first.authenticatorSelection.authenticatorAttachment, "cross-platform");
  assert.equal(first.authenticatorSelection.residentKey, "required");
  assert.equal(first.authenticatorSelection.requireResidentKey, true);
  assert.equal(first.authenticatorSelection.userVerification, "required");
  assert.equal(first.attestation, "none");
  assert.equal(ui.create.disabled, true);
  assert.equal(ui.signin.disabled, false);
  await ui.signin.click();
  const second = get.mock.calls[0].arguments[0].publicKey;
  assert.equal(second.rpId, "localhost");
  assert.equal(second.userVerification, "required");
  assert.notDeepEqual(second.challenge, first.challenge);
  assert.equal(second.allowCredentials.length, 1);
  assert.deepEqual(Buffer.from(second.allowCredentials[0].id), key.id);
  assert.deepEqual(second.allowCredentials[0].transports, ["usb"]);
  assert.equal(ui.cancel.hidden, true);
  assert.equal(ui.feedback.dataset.kind, "success");
  assert.match(ui.status.textContent, /Anmeldung erfolgreich/i);
});

test("a mismatched signature fails visibly and allows another sign-in", async t => {
  const key = securityKey();
  const get = key.get;
  key.get = async options => {
    const cred = await get(options);
    new Uint8Array(cred.response.authenticatorData)[36] ^= 1;
    return cred;
  };
  const ui = await page(t, key);
  await ui.create.click();
  await ui.signin.click();
  assert.equal(ui.feedback.dataset.kind, "error");
  assert.match(ui.status.textContent, /Signatur.*ungültig/i);
  assert.equal(ui.signin.disabled, false);
});

test("a new tab restores only the public key and ID, without triggering a prompt", async t => {
  const storage = memoryStorage();
  const key = securityKey();
  const create = t.mock.method(key, "create");
  const get = t.mock.method(key, "get");
  const first = await page(t, key, { storage });
  assert.equal(first.forget.hidden, true);
  await first.create.click();
  assert.equal(first.forget.hidden, false);
  const saved = storage.getItem(storageKey);
  assert.deepEqual(JSON.parse(saved), { id: encode(key.id), spki: encode(key.spki) });
  const reopened = await page(t, key, { storage });
  assert.equal(reopened.create.disabled, true);
  assert.equal(reopened.signin.disabled, false);
  assert.equal(create.mock.callCount(), 1);
  assert.equal(get.mock.callCount(), 0);
  await reopened.signin.click();
  assert.equal(get.mock.callCount(), 1);
  assert.equal(reopened.feedback.dataset.kind, "success");
  assert.deepEqual([...storage.entries], [["other-app", "keep"], [storageKey, saved]]);
});

test("forget asks first and removes only the test entry after confirmation", async t => {
  const storage = memoryStorage();
  const key = securityKey();
  let accepted = false;
  const confirm = t.mock.fn(() => accepted);
  const ui = await page(t, key, { storage, confirm });
  await ui.create.click();
  const saved = storage.getItem(storageKey);
  assert.ok(saved);
  await ui.forget.click();
  assert.equal(confirm.mock.callCount(), 1);
  assert.equal(storage.getItem(storageKey), saved);
  assert.equal(ui.signin.disabled, false);
  accepted = true;
  await ui.forget.click();
  assert.equal(confirm.mock.callCount(), 2);
  assert.deepEqual([...storage.entries], [["other-app", "keep"]]);
  assert.equal(ui.create.disabled, false);
  assert.equal(ui.signin.disabled, true);
  assert.equal(ui.forget.hidden, true);
  assert.equal((await page(t, key, { storage })).signin.disabled, true);
});

test("a restored credential ID alone does not authorize another public key", async t => {
  const storage = memoryStorage();
  const key = securityKey();
  await (await page(t, key, { storage })).create.click();
  const saved = JSON.stringify({ id: encode(key.id), spki: encode(securityKey().spki) });
  storage.setItem(storageKey, saved);
  const ui = await page(t, key, { storage });
  assert.equal(ui.signin.disabled, false);
  await ui.signin.click();
  assert.equal(ui.feedback.dataset.kind, "error");
  assert.match(ui.status.textContent, /Signatur.*ungültig/i);
  assert.equal(storage.getItem(storageKey), saved);
});

test("forget does not claim success if browser storage refuses removal", async t => {
  const storage = memoryStorage();
  const ui = await page(t, securityKey(), { storage, confirm: () => true });
  await ui.create.click();
  storage.removeItem = () => { throw new DOMException("Blocked", "SecurityError"); };
  await ui.forget.click();
  assert.equal(ui.feedback.dataset.kind, "error");
  assert.ok(storage.getItem(storageKey));
  assert.equal(ui.signin.disabled, false);
  assert.equal(ui.forget.hidden, false);
});

test("another tab or a page restored from history respects a forgotten record", async t => {
  const storage = memoryStorage();
  const ui = await page(t, securityKey(), { storage });
  await ui.create.click();
  const record = storage.getItem(storageKey);
  storage.removeItem(storageKey);
  await ui.storage({ key: storageKey });
  assert.equal(ui.signin.disabled, true);
  assert.equal(ui.create.hidden, false);
  storage.setItem(storageKey, record);
  await ui.storage({ key: storageKey });
  assert.equal(ui.signin.disabled, false);
  storage.removeItem(storageKey);
  await ui.pageshow({ persisted: true });
  assert.equal(ui.signin.disabled, true);
  assert.equal(ui.forget.hidden, true);
});

test("malformed JSON or an invalid public key blocks sign-in until forgotten", async t => {
  const storage = memoryStorage();
  const key = securityKey();
  const get = t.mock.method(key, "get");
  for (const bad of ["{", JSON.stringify({ id: encode(key.id), spki: "AA" })]) {
    storage.setItem(storageKey, bad);
    const ui = await page(t, key, { storage, confirm: () => true });
    assert.equal(ui.signin.disabled, true);
    await ui.signin.click();
    assert.equal(get.mock.callCount(), 0);
    assert.equal(ui.forget.hidden, false);
    await ui.forget.click();
    assert.equal(storage.getItem(storageKey), null);
    assert.equal(ui.create.disabled, false);
  }
});

test("blocked storage or a failed write still permits sign-in in this tab", async t => {
  const full = memoryStorage();
  full.setItem = () => { throw new DOMException("Full", "QuotaExceededError"); };
  const blocked = { get storage() { throw new DOMException("Blocked", "SecurityError"); } };
  for (const options of [blocked, { storage: full }]) {
    const key = securityKey();
    const ui = await page(t, key, options);
    await ui.create.click();
    assert.equal(ui.signin.disabled, false);
    await ui.signin.click();
    assert.equal(ui.feedback.dataset.kind, "success");
    const reopened = await page(t, key, options);
    assert.equal(reopened.signin.disabled, true);
    assert.equal(reopened.create.disabled, false);
  }
  assert.deepEqual([...full.entries], [["other-app", "keep"]]);
});
