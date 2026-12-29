# SPDX-License-Identifier: AGPL-3.0-only
"""Exercise the actual HID/CTAP/PIN/vault C code via python-fido2, without USB."""
from collections import deque
from contextlib import contextmanager
from hashlib import sha256
from pathlib import Path
import secrets
import subprocess
import sys
import tempfile

from fido2.client import DefaultClientDataCollector, Fido2Client, UserInteraction
from fido2.ctap import CtapError
from fido2.ctap2 import Ctap2
from fido2.ctap2.credman import CredentialManagement
from fido2.ctap2.pin import ClientPin, PinProtocolV1, PinProtocolV2
from fido2.hid import CtapHidDevice, HidDescriptor
from fido2.server import Fido2Server
from fido2.webauthn import PublicKeyCredentialDescriptor, PublicKeyCredentialUserEntity
from fido2.webauthn import PublicKeyCredentialRpEntity, ResidentKeyRequirement, UserVerificationRequirement

ERR = CtapError.ERR
PERM = ClientPin.PERMISSION
RP = "login.example.invalid"
OTHER = "other.example.invalid"
RP_HASH = sha256(RP.encode()).digest()
PARAMS = [{"type": "public-key", "alg": -7}]
DESC = HidDescriptor("simulated", 0x2e8a, 0x10fe, 64, 64, "PicoKeys simulator", None)


@contextmanager
def rejected(expected):
    try:
        yield
    except CtapError as e:
        assert e.code == expected, (e.code, expected)
    else:
        raise AssertionError(f"Expected {expected}")


class Connection:
    def __init__(self, path):
        self.queue = deque()
        self.process = subprocess.Popen([sys.argv[1]], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        text=True, encoding="ascii", cwd=path)

    def send(self, line):
        print(line, file=self.process.stdin, flush=True)
        while True:
            result = self.process.stdout.readline()
            if not result:
                raise RuntimeError("Simulator terminated")
            if result.strip() == ".":
                return
            packet = bytes.fromhex(result.strip())
            assert len(packet) == 64
            self.queue.append(packet)

    def write_packet(self, data):
        assert len(data) == 64
        self.send(data.hex())

    def read_packet(self):
        return self.queue.popleft()

    def close(self):
        self.process.stdin.close()
        if self.process.wait(timeout=5):
            raise RuntimeError("Simulator failed")
        self.process.stdout.close()

    @contextmanager
    def press(self):
        self.send("!")
        yield
        self.send("?")


@contextmanager
def boot(path, protocol):
    conn = Connection(path)
    try:
        api = Ctap2(CtapHidDevice(DESC, conn))
        yield conn, api, ClientPin(api, protocol)
        assert not conn.queue
        conn.send("#")
    finally:
        conn.close()


def auth(pin_client, pin, hash_, permission, rp=RP):
    tok = pin_client.get_pin_token(pin, permission, rp)
    proto = pin_client.protocol
    return dict(pin_uv_protocol=proto.VERSION, pin_uv_param=proto.authenticate(tok, hash_))


def register(conn, api, client, pin, account):
    challenge = secrets.token_bytes(32)
    user = {"id": secrets.token_bytes(24), "name": account, "displayName": "Test " + account}
    args = (challenge, {"id": RP, "name": "Local test"}, user, PARAMS)
    with rejected(ERR.PUAT_REQUIRED):
        api.make_credential(*args, options={"rk": True})
    proof = auth(client, pin, challenge, PERM.MAKE_CREDENTIAL)
    with rejected(ERR.UNSUPPORTED_OPTION):
        api.make_credential(*args, options={"rk": False}, **proof)
    with rejected(ERR.USER_ACTION_TIMEOUT):
        api.make_credential(*args, options={"rk": True}, **proof)
    with conn.press():
        response = api.make_credential(*args, options={"rk": True}, **proof)
    conn.send("-")
    data = response.auth_data
    credential = data.credential_data
    assert response.fmt == "packed" and response.att_stmt["alg"] == -7
    assert data.flags & 0x45 == 0x45 and data.rp_id_hash == RP_HASH
    credential.public_key.verify(data + challenge, response.att_stmt["sig"])
    with rejected(ERR.PIN_TOKEN_EXPIRED):
        api.make_credential(*args, options={"rk": True}, **proof)
    desc = {"type": "public-key", "id": credential.credential_id}
    proof = auth(client, pin, challenge, PERM.MAKE_CREDENTIAL)
    with conn.press(), rejected(ERR.CREDENTIAL_EXCLUDED):
        api.make_credential(*args, exclude_list=[desc], options={"rk": True}, **proof)
    return user["id"], credential


def check(protocol):
    pin = secrets.token_hex(8)
    changed = secrets.token_hex(10)
    with tempfile.TemporaryDirectory() as path:
        with boot(path, protocol) as (conn, api, client):
            info = api.get_info()
            assert info.options["rk"] and info.options["alwaysUv"] and not info.options["clientPin"]
            assert info.min_pin_length == 8 and info.pin_uv_protocols == [2, 1]
            with rejected(ERR.PIN_POLICY_VIOLATION):
                client.set_pin(secrets.token_hex(3))
            client.set_pin(pin)
            assert api.get_info().options["clientPin"]
            keys = dict(register(conn, api, client, pin, u) for u in ("test-alpha", "test-beta"))
            assert len(keys) == 2 and len({c.credential_id for c in keys.values()}) == 2
            client.change_pin(pin, changed)
            with rejected(ERR.PIN_INVALID):
                client.get_pin_token(pin)
            assert client.get_pin_retries() == (7, False)
        image = (Path(path)/"test.nor").read_bytes()
        assert len(image) == 65536
        for item in (pin.encode(), changed.encode(), RP.encode(), b"test-alpha", b"test-beta", *keys):
            assert item not in image

        with boot(path, protocol) as (conn, api, client):
            assert client.get_pin_retries() == (7, False)
            picked = next(iter(keys.values()))
            desc = {"type": "public-key", "id": picked.credential_id}
            with rejected(ERR.NO_CREDENTIALS):
                api.get_assertion(OTHER, bytes(32), [desc], options={"up": False})
            probe = api.get_assertion(RP, bytes(32), [desc], options={"up": False})
            assert not probe.user and not probe.auth_data.flags
            challenge = secrets.token_bytes(32)
            proof = auth(client, changed, challenge, PERM.GET_ASSERTION)
            assert client.get_pin_retries() == (8, False)
            with rejected(ERR.PIN_AUTH_INVALID):
                api.get_assertion(OTHER, challenge, **proof)
            with rejected(ERR.PIN_AUTH_INVALID):
                api.get_assertion(RP, secrets.token_bytes(32), **proof)
            conn.send("+30001")
            with rejected(ERR.PIN_TOKEN_EXPIRED):
                api.get_assertion(RP, challenge, **proof)
            proof = auth(client, changed, challenge, PERM.GET_ASSERTION)
            with conn.press():
                answers = api.get_assertions(RP, challenge, **proof)
            conn.send("-")
            assert len(answers) == 2 and {a.user["id"] for a in answers} == set(keys)
            for a in answers:
                k = keys[a.user["id"]]
                assert a.credential["id"] == k.credential_id
                assert a.auth_data.rp_id_hash == RP_HASH and a.auth_data.flags & 5 == 5
                k.public_key.verify(a.auth_data + challenge, a.signature)
            with rejected(ERR.NOT_ALLOWED):
                api.get_next_assertion()

            # An unscoped CTAP 2.0 token must also work for a single allow-list entry.
            tok = client.get_pin_token(changed)
            challenge = secrets.token_bytes(32)
            with conn.press():
                answer = api.get_assertion(RP, challenge, [desc], pin_uv_protocol=protocol.VERSION,
                                           pin_uv_param=protocol.authenticate(tok, challenge))
            picked.public_key.verify(answer.auth_data + challenge, answer.signature)
            conn.send("-")

            tok = client.get_pin_token(changed, PERM.CREDENTIAL_MGMT)
            cm = CredentialManagement(api, protocol, tok)
            assert cm.get_metadata() == {1: 2, 2: 30}
            assert [r[4] for r in cm.enumerate_rps()] == [RP_HASH]
            entries = cm.enumerate_creds(RP_HASH)
            assert {e[6]["id"] for e in entries} == set(keys)
            first = PublicKeyCredentialDescriptor.from_dict(entries[0][7])
            user = PublicKeyCredentialUserEntity(id=entries[0][6]["id"], name="renamed")
            with conn.press():
                cm.update_user_info(first, user)
            assert "renamed" in {e[6]["name"] for e in cm.enumerate_creds(RP_HASH)}
            with rejected(ERR.USER_ACTION_TIMEOUT):
                cm.delete_cred(first)
            with conn.press():
                cm.delete_cred(first)
            assert cm.get_metadata() == {1: 1, 2: 31}
            conn.send("+120001")
            conn.send("-")
            with rejected(ERR.PIN_TOKEN_EXPIRED):
                cm.get_metadata()
            with rejected(ERR.NOT_ALLOWED):
                api.reset()

        # Reboot closes the temporary block but preserves the total attempt count.
        for remaining in (8, 5, 2):
            with boot(path, protocol) as (conn, api, client):
                assert client.get_pin_retries() == (remaining, False)
                for i in range(min(remaining, 3)):
                    status = (ERR.PIN_BLOCKED if remaining-i == 1 else
                              ERR.PIN_AUTH_BLOCKED if i == 2 else ERR.PIN_INVALID)
                    with rejected(status):
                        client.get_pin_token(secrets.token_hex(9))
                with rejected(status):
                    client.get_pin_token(changed)
        with boot(path, protocol) as (conn, api, client):
            assert client.get_pin_retries()[0] == 0
            with rejected(ERR.USER_ACTION_TIMEOUT):
                api.reset()
            with conn.press():
                api.reset()
            assert not api.get_info().options["clientPin"]
        assert (Path(path)/"test.nor").read_bytes() == b"\xff"*65536
    print(f"PASS python-fido2 HID protocol {protocol.VERSION}, creation, signatures, management, retries, reset")


def webauthn():
    """Local WebAuthn client and relying party. No HTTP, real credentials or device access."""
    pin = secrets.token_hex(10)

    class TestUser(UserInteraction):
        def request_pin(self, permissions, rp_id):
            assert rp_id == RP
            return pin

    server = Fido2Server(PublicKeyCredentialRpEntity(id=RP, name="Test service"))
    account = PublicKeyCredentialUserEntity(id=secrets.token_bytes(26), name="test-user")
    collector = DefaultClientDataCollector("https://" + RP)
    uv = UserVerificationRequirement.REQUIRED
    with tempfile.TemporaryDirectory() as path:
        with boot(path, PinProtocolV2()) as (conn, api, client):
            client.set_pin(pin)
            app = Fido2Client(api.device, collector, TestUser())
            options, state = server.register_begin(account, user_verification=uv,
                                                   resident_key_requirement=ResidentKeyRequirement.REQUIRED)
            with conn.press():
                registration = app.make_credential(options.public_key)
            credential = server.register_complete(state, registration).credential_data
            assert credential is not None
        with boot(path, PinProtocolV2()) as (conn, api, client):
            app = Fido2Client(api.device, collector, TestUser())
            for allowed in (None, [credential]):
                options, state = server.authenticate_begin(allowed, user_verification=uv)
                with conn.press():
                    answer = app.get_assertion(options.public_key).get_response(0)
                assert answer.response.user_handle == account.id
                assert server.authenticate_complete(state, [credential], answer) == credential
                conn.send("-")
    print("PASS local WebAuthn registration, restart and sign-in with and without allow-list")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Tests require Python assertions")
    for p in (PinProtocolV1(), PinProtocolV2()):
        check(p)
    webauthn()
