// SPDX-License-Identifier: AGPL-3.0-only
// Run with node --test webtest/tests/verify_test.mjs. No USB device or server needed.
import assert from "node:assert/strict";
import { test } from "node:test";
import { verifyAssertion, verifyRegistration } from "../verify.js";

const origin = "http://localhost:8765";
const random = () => crypto.getRandomValues(new Uint8Array(32));
const createChallenge = random();
const getChallenge = random();
const id = random();
const userId = random();
const utf8 = text => new TextEncoder().encode(text);
const base64url = bytes => Buffer.from(bytes).toString("base64url");
const sha256 = async data => new Uint8Array(await crypto.subtle.digest("SHA-256", data));
const pair = await crypto.subtle.generateKey(
  { name: "ECDSA", namedCurve: "P-256" }, false, ["sign", "verify"]
);
const spki = await crypto.subtle.exportKey("spki", pair.publicKey);
const point = new Uint8Array(await crypto.subtle.exportKey("raw", pair.publicKey));
// COSE EC2 public key. Algorithm ES256, curve P-256, x and y as byte strings.
const cose = Uint8Array.of(
  0xa5, 1, 2, 3, 0x26, 0x20, 1, 0x21, 0x58, 32, ...point.slice(1, 33),
  0x22, 0x58, 32, ...point.slice(33)
);

function clientData(type, challenge, overrides) {
  return utf8(JSON.stringify({
    type, origin, challenge: base64url(challenge), crossOrigin: false, ...overrides
  })).buffer;
}

function credential(rawId, response) {
  return {
    type: "public-key", authenticatorAttachment: "cross-platform",
    rawId: rawId.slice().buffer, id: base64url(rawId), response
  };
}

async function authData(rp, flags, attestedId) {
  const hash = await sha256(utf8(rp));
  const header = Uint8Array.of(...hash, flags, 0, 0, 0, 0);
  if (!attestedId) return header;
  return Uint8Array.of(
    ...header, ...new Uint8Array(16), 0, attestedId.length, ...attestedId, ...cose
  );
}

async function registration({
  rp = "localhost", flags = 0x45, attestedId = id, client, alg = -7, publicKey = spki
} = {}) {
  const auth = await authData(rp, flags, attestedId);
  return credential(id, {
    clientDataJSON: clientData("webauthn.create", createChallenge, client),
    getAuthenticatorData: () => auth.buffer,
    getPublicKeyAlgorithm: () => alg,
    getPublicKey: () => publicKey,
    getTransports: () => ["usb"]
  });
}

// WebCrypto signs as r || s. A WebAuthn ES256 response uses a DER SEQUENCE
// of the two minimal positive INTEGERs.
function derInteger(bytes) {
  let start = 0;
  while (start < bytes.length - 1 && bytes[start] === 0) ++start;
  const pad = bytes[start] & 0x80 ? [0] : [];
  return [2, bytes.length - start + pad.length, ...pad, ...bytes.slice(start)];
}

async function assertion({
  rp = "localhost", flags = 0x05, client, rawId = id, user = userId
} = {}) {
  const auth = await authData(rp, flags);
  const json = clientData("webauthn.get", getChallenge, client);
  // Sign even malformed client data and flags, so a failed signature check
  // cannot accidentally mask a missing policy check.
  const signed = Uint8Array.of(...auth, ...await sha256(json));
  const raw = new Uint8Array(await crypto.subtle.sign(
    { name: "ECDSA", hash: "SHA-256" }, pair.privateKey, signed
  ));
  assert.equal(raw.length, 64);
  const r = derInteger(raw.slice(0, 32));
  const s = derInteger(raw.slice(32));
  return credential(rawId, {
    clientDataJSON: json, authenticatorData: auth.buffer,
    userHandle: user.slice().buffer,
    signature: Uint8Array.of(0x30, r.length + s.length, ...r, ...s).buffer
  });
}

const enroll = cred => verifyRegistration(cred, createChallenge, origin);
const check = (cred, registered) => verifyAssertion(cred, getChallenge, origin, registered, userId);

test("a fresh ES256 registration verifies a signed assertion", async () => {
  const registered = await enroll(await registration());
  assert.deepEqual(registered.id, id);
  assert.ok(registered.key instanceof CryptoKey);
  assert.equal(registered.key.type, "public");
  assert.equal(registered.key.algorithm.namedCurve, "P-256");
  assert.equal(await check(await assertion(), registered), true);
});

test("the allowed credential may omit its user handle", async () => {
  const registered = await enroll(await registration());
  const cred = await assertion();
  cred.response.userHandle = null;
  assert.equal(await check(cred, registered), true);
});

test("registration requires an external key when transport metadata is present", async () => {
  const platform = await registration();
  platform.authenticatorAttachment = "platform";
  await assert.rejects(enroll(platform));
  const internal = await registration();
  internal.response.getTransports = () => ["internal"];
  await assert.rejects(enroll(internal));
});

test("rawId must agree with the base64url credential ID", async () => {
  const cred = await registration();
  cred.id = base64url(random());
  await assert.rejects(enroll(cred));
});

test("changing only the signed counter invalidates the assertion", async () => {
  const registered = await enroll(await registration());
  const cred = await assertion();
  new Uint8Array(cred.response.authenticatorData)[36] ^= 1;
  await assert.rejects(check(cred, registered));
});

for (const [label, client] of [
  ["wrong origin port", { origin: "http://localhost:8764" }],
  ["wrong challenge", { challenge: base64url(random()) }],
  ["non-string challenge", { challenge: [1, 2, 3] }],
  ["cross-origin request", { crossOrigin: true }]
]) {
  test("both ceremonies reject " + label, async () => {
    await assert.rejects(enroll(await registration({ client })));
    const registered = await enroll(await registration());
    await assert.rejects(check(await assertion({ client }), registered));
  });
}

for (const [label, options] of [
  ["assertion client data", { client: { type: "webauthn.get" } }],
  ["wrong RP ID hash", { rp: "example.invalid" }],
  ["absent user presence", { flags: 0x44 }],
  ["absent user verification", { flags: 0x41 }],
  ["absent attested data flag", { flags: 0x05 }],
  ["backup-eligible passkey", { flags: 0x4d }],
  ["different embedded credential ID", { attestedId: random() }],
  ["another COSE algorithm", { alg: -257 }],
  ["missing public key", { publicKey: null }],
  ["malformed SPKI", { publicKey: new ArrayBuffer(8) }]
]) {
  test("registration rejects " + label, async () => {
    await assert.rejects(enroll(await registration(options)));
  });
}

for (const [label, options] of [
  ["registration client data", { client: { type: "webauthn.create" } }],
  ["wrong RP ID hash", { rp: "example.invalid" }],
  ["absent user presence", { flags: 0x04 }],
  ["absent user verification", { flags: 0x01 }],
  ["unexpected attested data flag", { flags: 0x45 }],
  ["backed-up passkey", { flags: 0x1d }],
  ["another credential", { rawId: random() }],
  ["another user handle", { user: random() }]
]) {
  test("assertion rejects " + label, async () => {
    const registered = await enroll(await registration());
    await assert.rejects(check(await assertion(options), registered));
  });
}

for (const [label, change] of [
  ["changed signature", sig => { sig[sig.length - 1] ^= 1; return sig; }],
  ["truncated signature", sig => sig.slice(0, -1)],
  ["trailing data", sig => Uint8Array.of(...sig, 0)],
  // This encodes the same mathematical r and s as the valid signature.
  ["redundant INTEGER padding", sig =>
    Uint8Array.of(0x30, sig[1] + 1, 2, sig[3] + 1, 0, ...sig.slice(4))]
]) {
  test("assertion rejects " + label, async () => {
    const registered = await enroll(await registration());
    const cred = await assertion();
    cred.response.signature = change(new Uint8Array(cred.response.signature)).buffer;
    await assert.rejects(check(cred, registered));
  });
}
