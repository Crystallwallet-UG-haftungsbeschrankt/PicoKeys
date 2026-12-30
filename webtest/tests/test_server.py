# SPDX-License-Identifier: AGPL-3.0-only
"""Loopback-only tests with temporary static files and no browser or USB access."""

import contextlib
import http.client
import importlib.util
import io
from pathlib import Path
import socket
import tempfile
import threading
import unittest
from unittest import mock


spec = importlib.util.spec_from_file_location("webtest_server", Path(__file__).resolve().parents[1] / "server.py")
server = importlib.util.module_from_spec(spec)
spec.loader.exec_module(server)


class ServerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.root = Path(temp.name)
        for name in ("index.html", "style.css", "app.js", "verify.js", "other.txt"):
            (cls.root / name).write_bytes(("fixture " + name).encode())
        cls.assets = server.load_assets(cls.root)
        cls.httpd = server.LocalServer(0, cls.assets)
        cls.addClassCleanup(cls.httpd.server_close)
        cls.port = cls.httpd.server_port
        cls.host = f"localhost:{cls.port}"
        thread = threading.Thread(target=cls.httpd.serve_forever, daemon=True)
        thread.start()
        cls.addClassCleanup(thread.join)
        cls.addClassCleanup(cls.httpd.shutdown)

    def request(self, path="/", method="GET", hosts=None, headers=(), body=None):
        # Send once. A rejected request closes immediately, so writing a
        # separate body afterward can race the connection close on Windows.
        lines = [f"{method} {path} HTTP/1.1"]
        lines.extend(f"Host: {value}" for value in ([self.host] if hosts is None else hosts))
        lines.extend(f"{name}: {value}" for name, value in headers)
        packet = ("\r\n".join(lines) + "\r\n\r\n").encode() + (body or b"")
        with socket.create_connection(("127.0.0.1", self.port), timeout=3) as sock:
            sock.sendall(packet)
            with http.client.HTTPResponse(sock, method=method) as res:
                res.begin()
                return res.status, res.headers, res.read()

    def test_exact_assets_and_headers(self):
        self.assertEqual(self.httpd.server_address, ("127.0.0.1", self.port))
        for path, mime in (("/", "text/html"), ("/index.html", "text/html"),
                           ("/style.css", "text/css"), ("/app.js", "text/javascript"),
                           ("/verify.js", "text/javascript")):
            with self.subTest(path=path):
                status, headers, body = self.request(path)
                self.assertEqual(status, 200)
                self.assertEqual(body, self.assets["/index.html" if path == "/" else path])
                self.assertEqual(headers.get_content_type(), mime)
                self.assertEqual(headers["Cache-Control"], "no-store")
                self.assertEqual(headers["X-Content-Type-Options"], "nosniff")
                self.assertEqual(headers["X-Frame-Options"], "DENY")
                self.assertNotIn("Set-Cookie", headers)
                self.assertNotIn("Access-Control-Allow-Origin", headers)
                self.assertIn("connect-src 'none'", headers["Content-Security-Policy"])
                self.assertIn("script-src 'self'", headers["Content-Security-Policy"])
                self.assertNotIn("unsafe-", headers["Content-Security-Policy"])
                status, headers, data = self.request(path, "HEAD")
                self.assertEqual((status, data), (200, b""))
                self.assertEqual(int(headers["Content-Length"]), len(body))

    def test_rejects_noncanonical_hosts_and_origins(self):
        for hosts in ([], [self.host] * 2, ["localhost"], ["localhost:0"],
                      [f"127.0.0.1:{self.port}"], [f"localhost.example:{self.port}"]):
            with self.subTest(hosts=hosts):
                self.assertEqual(self.request(hosts=hosts)[0], 400)
        self.assertEqual(self.request(headers=[("Origin", "https://example.invalid")])[0], 403)
        self.assertEqual(self.request(headers=[("Origin", "http://" + self.host)])[0], 200)

    def test_rejects_noncanonical_and_unlisted_paths(self):
        for path in ("/other.txt", "/server.py", "/../index.html", "/%69ndex.html",
                     "/app.js?token=example", "/./style.css", "//index.html", "http://" + self.host + "/"):
            with self.subTest(path=path):
                status, _, data = self.request(path)
                self.assertIn(status, (400, 404))
                self.assertEqual(data, b"")

    def test_no_submission_or_request_logs(self):
        log = io.StringIO()
        with contextlib.redirect_stderr(log), contextlib.redirect_stdout(log):
            for method in ("POST", "PUT", "DELETE", "OPTIONS", "TRACE"):
                status, headers, data = self.request("/?sensitive", method,
                                                     headers=[("Content-Length", "6")], body=b"secret")
                self.assertEqual((status, data), (405, b""))
                self.assertEqual(headers["Allow"], "GET, HEAD")
            self.assertEqual(self.request(headers=[("Content-Length", "1")])[0], 400)
            self.assertEqual(self.request(headers=[("Transfer-Encoding", "chunked")])[0], 400)
            self.assertEqual(self.request(headers=[("Expect", "100-continue")])[0], 417)
        self.assertEqual(log.getvalue(), "")

    def test_second_launch_only_reuses_matching_server(self):
        out = io.StringIO()
        with mock.patch.object(server, "load_assets", return_value=self.assets) as load, \
                mock.patch.object(server.webbrowser, "open") as launch, \
                contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            args = ["--port", str(self.port)]
            self.assertEqual(server.main(args + ["--no-browser"]), 0)
            launch.assert_not_called()
            self.assertEqual(server.main(args), 0)
            launch.assert_called_once_with("http://" + self.host + "/", new=2)
            launch.reset_mock()
            load.return_value = {**self.assets, "/verify.js": b"different content"}
            self.assertEqual(server.main(args), 1)
            launch.assert_not_called()

    def test_missing_files_and_invalid_ports(self):
        with tempfile.TemporaryDirectory() as directory:
            with self.assertRaises(OSError):
                server.load_assets(Path(directory))
        for port in ("-1", "0", "65536", "abc"):
            with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                server.main(["--port", port, "--no-browser"])


if __name__ == "__main__":
    unittest.main()
