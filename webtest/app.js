// SPDX-License-Identifier: AGPL-3.0-only
import { verifyRegistration, verifyAssertion, encodeRecord, decodeRecord } from "./verify.js";

const el = selector => document.querySelector(selector);
const create = el("#create");
const signin = el("#signin");
const forget = el("#forget");
const recordName = "picokeys.webtest.v1";
const cancel = el("#cancel");
const lang = el("#lang");
const translated = [...document.querySelectorAll("[data-en]")].map(node => [node, node.textContent]);
const userId = new TextEncoder().encode("picokeys.local.browser.v2");
const supported = Boolean(window.isSecureContext && location.hostname === "localhost" &&
  window.PublicKeyCredential && navigator.credentials?.create && navigator.credentials?.get &&
  window.crypto?.subtle && ["getPublicKey", "getAuthenticatorData", "getPublicKeyAlgorithm"]
    .every(method => typeof window.AuthenticatorAttestationResponse?.prototype[method] === "function"));

const messages = {
  ready: ["Noch keine Prüfdaten in diesem Browser. Wenn dein Pico schon eine PIN hat, verwende sie weiter.",
    "No test record in this browser yet. If your Pico already has a PIN, keep using it."],
  restored: ["Testdaten gefunden. Wähle „Anmeldung testen“ und verwende die vorhandene Schlüssel-PIN.",
    "Test record found. Select “Test sign-in” and use your existing security key PIN."],
  temporary: ["Der Browser konnte die Prüfdaten nicht speichern. Du kannst die Anmeldung in diesem Tab testen.",
    "The browser could not save the test record. You can still test sign-in in this tab."],
  broken: ["Die gespeicherten Prüfdaten sind ungültig. Vergiss sie in diesem Browser und registriere den Test-Passkey erneut.",
    "The saved record is invalid. Forget it in this browser and register the test passkey again."],
  forgotten: ["Die Prüfdaten für diesen Test wurden im Browser entfernt. Passkey und PIN auf dem Pico bleiben erhalten.",
    "The browser's test record has been removed. The passkey and PIN on the Pico are unchanged."],
  removeFailed: ["Der Browser hat die Löschung der Testdaten nicht zugelassen.",
    "The browser did not allow the test record to be removed."],
  unsupported: ["Öffne diese Seite über Start.cmd mit einer aktuellen Version von Edge oder Chrome.",
    "Use Start.cmd to open this page in a current version of Edge or Chrome."],
  wait: ["Wähle in Windows den Sicherheitsschlüssel. Gib die PIN nur dort ein. Drücke BOOTSEL, wenn die LED blinkt.",
    "Choose the security key in Windows. Enter the PIN only there. Press BOOTSEL when the LED flashes."],
  registered: ["Passkey erstellt. Klicke jetzt auf „Anmeldung testen“.",
    "Passkey created. Now select “Test sign-in”."],
  verified: ["Anmeldung erfolgreich. Die Signatur stimmt mit dem erstellten Passkey überein.",
    "Sign-in successful. The signature matches the passkey you just registered."],
  cancelled: ["Vorgang abgebrochen. Du kannst es erneut versuchen.", "Cancelled. You can try again."],
  NotAllowedError: ["Windows hat den Vorgang nicht abgeschlossen. Prüfe, ob der Pico eingesteckt ist, und wähle „Sicherheitsschlüssel“. Auch Abbruch oder Zeitablauf führen zu dieser Meldung.",
    "Windows did not complete the request. Check the Pico connection and select “Security key”. Cancelling or timing out can also cause this message."],
  InvalidStateError: ["Dieser Test-Passkey ist auf dem Schlüssel bereits vorhanden.",
    "This test passkey is already registered on the key."],
  device: ["Wähle den eingesteckten USB-Sicherheitsschlüssel in Windows.",
    "Select the connected USB security key in Windows."],
  signature: ["Die Signatur ist ungültig. Die Anmeldung wurde abgelehnt.",
    "Invalid signature. Sign-in was rejected."],
  failed: ["Prüfung fehlgeschlagen. Verwende denselben USB-Schlüssel für beide Schritte.",
    "Verification failed. Use the same USB security key for both steps."],
  unknown: ["Windows oder der Browser konnte den Vorgang nicht abschließen. Prüfe die Meldung im Sicherheitsdialog.",
    "Windows or your browser could not complete the request. Check the message in the security dialog."],
};
let english = false;
let registration = null;
let recordState = "empty";
let reading = false;
let refreshNeeded = false;
let pending = null;
let message = supported ? "ready" : "unsupported";
let kind = supported ? "ready" : "error";
let detail = "";

function render() {
  const busy = reading || !!pending;
  create.hidden = recordState !== "empty";
  create.disabled = !supported || busy || create.hidden;
  forget.hidden = !create.hidden;
  forget.disabled = busy || forget.hidden;
  signin.disabled = !registration || busy;
  el("#recordInfo").textContent = descriptions[recordState][english ? 1 : 0];
  cancel.hidden = !pending;
  el("#step1").classList.toggle("done", !!registration);
  el("#step2").classList.toggle("active", !!registration);
  el("#step2").classList.toggle("done", message === "verified");
  el(".feedback").dataset.kind = kind;
  el("#status").textContent = messages[message][english ? 1 : 0] + detail;
}

const descriptions = {
  empty: ["Einmalig auf dem Pico anlegen. Dieser Browser merkt sich die Kennung und den öffentlichen Schlüssel für „Pico-Webtest“.",
    "Create once on your Pico. This browser remembers the ID and public key for “Pico-Webtest”."],
  saved: ["Die öffentlichen Prüfdaten für „Pico-Webtest“ sind in diesem Browser gespeichert.",
    "This browser has saved the public verification data for “Pico-Webtest”."],
  temporary: ["Die öffentlichen Prüfdaten sind nur in diesem Tab verfügbar.",
    "The public test record is available only in this tab."],
  broken: ["Ungültiger Eintrag im Browser. Die PIN auf dem Pico ist davon unabhängig.",
    "Invalid browser record. This does not affect the PIN on your Pico."],
};

async function restore() {
  if (!supported) return render();
  if (pending || reading) {
    refreshNeeded = true;
    return;
  }
  reading = true;
  render();
  let text = null;
  // Storage may be disabled even on localhost. A fresh test still works in memory.
  try { text = window.localStorage.getItem(recordName); } catch { /* session only */ }
  registration = null;
  recordState = "empty";
  if (text !== null) {
    try {
      registration = await decodeRecord(text);
      recordState = "saved";
    } catch {
      recordState = "broken";
    }
  }
  reading = false;
  if (refreshNeeded) {
    refreshNeeded = false;
    return restore();
  }
  if (recordState === "broken") status("broken", "error");
  else status(registration ? "restored" : "ready", registration ? "success" : "ready");
}

forget.addEventListener("click", () => {
  if (forget.disabled) return;
  const question = english
    ? "Forget the test record in this browser? The PIN and passkey stay on the Pico. You will need to register again to run this test."
    : "Prüfdaten in diesem Browser vergessen? PIN und Passkey bleiben auf dem Pico. Für einen weiteren Test ist eine erneute Registrierung nötig.";
  if (!window.confirm(question)) return;
  if (recordState !== "temporary") {
    try { window.localStorage.removeItem(recordName); }
    catch { return status("removeFailed", "error"); }
  }
  registration = null;
  recordState = "empty";
  status("forgotten", "ready");
  create.focus();
});

function status(name, state, code = "") {
  message = name;
  kind = state;
  detail = code ? " (" + code + ")" : "";
  render();
}

lang.addEventListener("click", () => {
  english = !english;
  document.documentElement.lang = english ? "en" : "de";
  document.title = english ? "PicoKeys · Local passkey test" : "PicoKeys · Lokaler Passkey-Test";
  lang.lang = english ? "de" : "en";
  lang.textContent = english ? "Deutsch" : "English";
  for (const [node, german] of translated) node.textContent = english ? node.dataset.en : german;
  render();
});

async function run(enroll) {
  if (!supported || pending || reading || (enroll ? create.disabled : signin.disabled)) return;
  const controller = new AbortController();
  const signal = controller.signal;
  pending = controller;
  status("wait", "busy");
  try {
    const challenge = crypto.getRandomValues(new Uint8Array(32));
    const common = { challenge, hints: ["security-key"], timeout: 120000 };
    if (enroll) {
      const credential = await navigator.credentials.create({ signal, publicKey: {
        ...common,
        rp: { id: "localhost", name: "PicoKeys" },
        user: { id: userId, name: "Pico-Webtest", displayName: "Pico-Webtest" },
        pubKeyCredParams: [{ type: "public-key", alg: -7 }],
        authenticatorSelection: {
          authenticatorAttachment: "cross-platform", residentKey: "required",
          requireResidentKey: true, userVerification: "required",
        },
        attestation: "none",
      } });
      const result = await verifyRegistration(credential, challenge, location.origin);
      if (signal.aborted) throw new DOMException("Cancelled", "AbortError");
      registration = result;
      try {
        window.localStorage.setItem(recordName, encodeRecord(result));
        recordState = "saved";
        status("registered", "success");
      } catch {
        recordState = "temporary";
        status("temporary", "notice");
      }
    } else {
      const credential = await navigator.credentials.get({ signal, publicKey: {
        ...common,
        rpId: "localhost", userVerification: "required",
        allowCredentials: [{ type: "public-key", id: registration.id, transports: ["usb"] }],
      } });
      await verifyAssertion(credential, challenge, location.origin, registration, userId);
      if (signal.aborted) throw new DOMException("Cancelled", "AbortError");
      status("verified", "success");
    }
  } catch (error) {
    if (signal.aborted || error.name === "AbortError") status("cancelled", "ready");
    else if (error.name === "NotAllowedError" || error.name === "InvalidStateError") status(error.name, "error");
    else if (error.message === "device" || error.message === "signature") status(error.message, "error");
    else if (error instanceof DOMException) status("unknown", "error", error.name);
    else status("failed", "error");
  } finally {
    pending = null;
    if (refreshNeeded) {
      refreshNeeded = false;
      await restore();
    } else render();
    (registration ? signin : create).focus();
  }
}

el("#host").textContent = location.host;
create.addEventListener("click", () => run(true));
signin.addEventListener("click", () => run(false));
cancel.addEventListener("click", () => pending?.abort());
window.addEventListener("storage", event => {
  if (event.key === recordName || event.key === null) return restore();
});
window.addEventListener("pageshow", event => {
  if (event.persisted && recordState !== "temporary") return restore();
});
await restore();
