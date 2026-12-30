# SPDX-License-Identifier: AGPL-3.0-only
"""Serve a read-only WebAuthn test page on the local computer."""

import argparse
import http.client
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import os
from pathlib import Path
import socket
from socketserver import TCPServer
import sys
import webbrowser


LOOPBACK = "127.0.0.1"
ASSETS = {
    "/index.html": "text/html",
    "/style.css": "text/css",
    "/app.js": "text/javascript",
    "/verify.js": "text/javascript",
}
HEADERS = {
    "Cache-Control": "no-store",
    "Content-Security-Policy": (
        "default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self' data:; "
        "connect-src 'none'; frame-ancestors 'none'; form-action 'none'; base-uri 'none'"
    ),
    "Permissions-Policy": (
        "publickey-credentials-create=(self), publickey-credentials-get=(self), "
        "camera=(), microphone=(), geolocation=()"
    ),
    "Cross-Origin-Opener-Policy": "same-origin",
    "Cross-Origin-Resource-Policy": "same-origin",
    "Referrer-Policy": "no-referrer",
    "X-Content-Type-Options": "nosniff",
    "X-Frame-Options": "DENY",
    "X-PicoKeys-Webtest": "1",
}


def load_assets(directory):
    """Snapshot only the four public files. Never open a request-derived path."""
    assets = {}
    for route in ASSETS:
        path = directory / route[1:]
        if path.is_symlink() or not path.is_file():
            raise OSError(f"Fehlende oder ungültige Datei {path.name}")
        assets[route] = path.read_bytes()
    return assets


def origin(port):
    return "http://localhost" if port == 80 else f"http://localhost:{port}"


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        # Never put request paths, headers or browser data in a log.
        pass

    def reply(self, status, route=None):
        self.close_connection = True
        data = self.server.assets[route] if route else b""
        self.send_response_only(status)
        if route:
            self.send_header("Content-Type", ASSETS[route] + "; charset=utf-8")
        if status == 405:
            self.send_header("Allow", "GET, HEAD")
        for key, value in HEADERS.items():
            self.send_header(key, value)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Connection", "close")
        self.end_headers()
        if self.command == "GET" and data:
            self.wfile.write(data)

    def send_error(self, code, message=None, explain=None):
        # Unsupported methods never receive a reflected HTML error page.
        self.reply(405 if code == 501 else code)

    def handle_expect_100(self):
        self.reply(417)
        return False

    def do_GET(self):
        port = self.server.server_port
        hosts = self.headers.get_all("Host", [])
        allowed = {f"localhost:{port}"}
        if port == 80:
            allowed.add("localhost")
        if len(hosts) != 1 or hosts[0].lower() not in allowed:
            return self.reply(400)
        if self.headers.get_all("Origin", []) not in ([], [origin(port)]):
            return self.reply(403)
        if "Transfer-Encoding" in self.headers or self.headers.get_all("Content-Length", []) not in ([], ["0"]):
            return self.reply(400)
        # BaseHTTPRequestHandler normalizes a leading double slash. Require
        # the original target to match exactly, with no query or encoding.
        if self.requestline != f"{self.command} {self.path} {self.request_version}":
            return self.reply(400)
        route = "/index.html" if self.path == "/" else self.path
        if route not in ASSETS:
            return self.reply(404)
        self.reply(200, route)

    do_HEAD = do_GET


class LocalServer(ThreadingHTTPServer):
    allow_reuse_address = os.name != "nt"
    allow_reuse_port = False

    def __init__(self, port, assets):
        self.assets = assets
        super().__init__((LOOPBACK, port), Handler)

    def server_bind(self):
        if os.name == "nt":
            self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        # Skip HTTPServer's getfqdn() reverse lookup. Only loopback is used.
        TCPServer.server_bind(self)
        self.server_name, self.server_port = self.server_address

    def get_request(self):
        client, address = super().get_request()
        client.settimeout(5)
        return client, address


def same_instance(port, assets):
    """Check the occupied local port directly, without proxies or redirects."""
    for path in ("/", *ASSETS):
        expected = assets["/index.html" if path == "/" else path]
        conn = http.client.HTTPConnection(LOOPBACK, port, timeout=1)
        try:
            conn.request("GET", path, headers={"Host": f"localhost:{port}"})
            with conn.getresponse() as res:
                if (res.status != 200 or res.getheader("Transfer-Encoding") is not None
                        or res.getheader("Content-Length") != str(len(expected))
                        or any(res.getheader(k) != v for k, v in HEADERS.items())
                        or res.read(len(expected) + 1) != expected):
                    return False
        except (OSError, http.client.HTTPException):
            return False
        finally:
            conn.close()
    return True


def show_page(port, no_browser):
    url = origin(port) + "/"
    print(f"PicoKeys WebAuthn-Test auf {url}", flush=True)
    if not no_browser:
        try:
            if webbrowser.open(url, new=2):
                return
        except (OSError, webbrowser.Error):
            pass
        print("Bitte die Adresse im Browser öffnen.")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765, help="Local port (default 8765)")
    parser.add_argument("--no-browser", action="store_true", help="Do not launch a browser")
    args = parser.parse_args(argv)
    if not 1 <= args.port <= 65535:
        parser.error("--port must be between 1 and 65535")
    try:
        assets = load_assets(Path(__file__).resolve().parent)
    except OSError as exc:
        print(f"Webtest konnte nicht geladen werden. {exc}", file=sys.stderr)
        return 1
    try:
        server = LocalServer(args.port, assets)
    except OSError:
        if same_instance(args.port, assets):
            print("Der Webtest läuft bereits im ersten Fenster.")
            show_page(args.port, args.no_browser)
            return 0
        print(f"Port {args.port} ist belegt oder nicht verfügbar. "
              "Bitte einen anderen Port mit --port wählen.", file=sys.stderr)
        return 1
    with server:
        print("Dieses Fenster beim Test geöffnet lassen. Zum Beenden Strg+C drücken oder das Fenster schließen.")
        try:
            show_page(args.port, args.no_browser)
            server.serve_forever()
        except KeyboardInterrupt:
            print("\nWebtest beendet.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
