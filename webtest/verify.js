// SPDX-License-Identifier: AGPL-3.0-only
// WebAuthn client-side checks for the local Pico-Webtest account.
// The browser supplies the SPKI public key. No attestation trust is claimed.
const rp = "localhost";
const encoder = new TextEncoder();
const decoder = new TextDecoder("utf-8", { fatal: true });

function requireCheck(ok, code) {
  if (!ok) throw new Error(code);
}

function bytes(value) {
  requireCheck(value instanceof ArrayBuffer || value instanceof Uint8Array, "format");
  return new Uint8Array(value);
}

function same(a, b) {
  return a.length === b.length && a.every((v, i) => v === b[i]);
}

function base64url(data) {
  return btoa(String.fromCharCode(...data)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
}

function decodeField(value, maxLength) {
  requireCheck(typeof value === "string" && value.length <= Math.ceil(maxLength * 4 / 3) &&
    /^[A-Za-z0-9_-]+$/.test(value), "format");
  const raw = atob(value.replace(/-/g, "+").replace(/_/g, "/"));
  const data = Uint8Array.from(raw, c => c.charCodeAt(0));
  requireCheck(data.length > 0 && data.length <= maxLength && base64url(data) === value, "format");
  return data;
}

async function publicRecord(id, spki) {
  requireCheck(spki.length > 0 && spki.length <= 256, "format");
  const key = await crypto.subtle.importKey("spki", spki,
    { name: "ECDSA", namedCurve: "P-256" }, false, ["verify"]);
  return { id, key, spki };
}

// Persist only the two public fields, never an entire WebAuthn response.
export function encodeRecord({ id, spki }) {
  return JSON.stringify({ id: base64url(id), spki: base64url(spki) });
}

export async function decodeRecord(text) {
  requireCheck(typeof text === "string" && text.length <= 2048, "format");
  const record = JSON.parse(text);
  requireCheck(record && typeof record === "object" && Object.keys(record).length === 2, "format");
  return publicRecord(decodeField(record.id, 1023), decodeField(record.spki, 256));
}

async function hash(data) {
  return new Uint8Array(await crypto.subtle.digest("SHA-256", data));
}

async function common(credential, challenge, origin, create) {
  requireCheck(new URL(origin).hostname === rp, "origin");
  requireCheck(credential?.type === "public-key" && credential.authenticatorAttachment !== "platform", "device");
  const id = bytes(credential.rawId);
  requireCheck(id.length > 0 && id.length <= 1023 && credential.id === base64url(id), "credential");
  const r = credential.response;
  const rawClient = bytes(r.clientDataJSON);
  const c = JSON.parse(decoder.decode(rawClient));
  requireCheck(c.type === (create ? "webauthn.create" : "webauthn.get"), "client");
  requireCheck(c.origin === origin && (c.crossOrigin === false || c.crossOrigin === undefined), "origin");
  requireCheck(challenge.length === 32 && c.challenge === base64url(challenge), "challenge");
  const auth = bytes(create ? r.getAuthenticatorData() : r.authenticatorData);
  requireCheck(auth.length >= 37 && same(auth.subarray(0, 32), await hash(encoder.encode(rp))), "rp");
  const flags = auth[32];
  requireCheck((flags & 5) === 5 && !!(flags & 0x40) === create, "presence");
  requireCheck((flags & 0x18) === 0, "device");
  return { id, auth, rawClient };
}

export async function verifyRegistration(credential, challenge, origin) {
  const { id, auth } = await common(credential, challenge, origin, true);
  requireCheck(auth.length > 55 + id.length && ((auth[53] << 8) | auth[54]) === id.length &&
    same(auth.subarray(55, 55 + id.length), id), "credential");
  const r = credential.response;
  const transports = r.getTransports?.() ?? [];
  requireCheck(!transports.length || transports.includes("usb"), "device");
  requireCheck(r.getPublicKeyAlgorithm() === -7, "algorithm");
  return publicRecord(id, bytes(r.getPublicKey()));
}

// WebAuthn returns ES256 signatures as a DER sequence. Web Crypto expects r || s.
function rawSignature(signature) {
  const der = bytes(signature);
  requireCheck(der.length >= 8 && der.length <= 72 && der[0] === 0x30 && der[1] === der.length - 2, "signature");
  const result = new Uint8Array(64);
  let pos = 2;
  for (let i = 1; i <= 2; i++) {
    requireCheck(der[pos++] === 2, "signature");
    let n = der[pos++];
    requireCheck(n >= 1 && n <= 33 && pos + n <= der.length && der[pos] < 128, "signature");
    if (der[pos] === 0) {
      requireCheck(n > 1 && der[pos + 1] >= 128, "signature");
      ++pos;
      --n;
    }
    requireCheck(n <= 32, "signature");
    result.set(der.subarray(pos, pos + n), 32 * i - n);
    pos += n;
  }
  requireCheck(pos === der.length, "signature");
  return result;
}

export async function verifyAssertion(credential, challenge, origin, registration, userId) {
  const { id, auth, rawClient } = await common(credential, challenge, origin, false);
  requireCheck(same(id, registration.id), "credential");
  const r = credential.response;
  // A single allowed credential already identifies the account. A handle,
  // when supplied by the authenticator, must match the registration as well.
  if (r.userHandle != null) requireCheck(same(bytes(r.userHandle), userId), "user");
  const message = new Uint8Array(auth.length + 32);
  message.set(auth);
  message.set(await hash(rawClient), auth.length);
  const ok = await crypto.subtle.verify({ name: "ECDSA", hash: "SHA-256" }, registration.key,
    rawSignature(r.signature), message);
  requireCheck(ok, "signature");
  return true;
}
