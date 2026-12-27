"""Offline CLI and redirect tests. CTest supplies the executable paths."""

import os
import ssl
import subprocess
import sys
import unittest
from contextlib import contextmanager
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from tempfile import TemporaryDirectory
from threading import Thread


@contextmanager
def serve(bodies, redirects=None, tls=None):
    requests = []

    class Handler(BaseHTTPRequestHandler):
        def do_GET(self):
            requests.append(self.path)
            if redirects and self.path in redirects:
                self.send_response(302)
                self.send_header("Location", redirects[self.path])
                self.send_header("Content-Length", "0")
                self.end_headers()
            elif self.path in bodies:
                self.send_response(200)
                self.send_header("Content-Length", str(len(bodies[self.path])))
                self.end_headers()
                self.wfile.write(bodies[self.path])
            else:
                self.send_error(404)

    with HTTPServer(("127.0.0.1", 0), Handler) as server:
        if tls:
            server.socket = tls.wrap_socket(server.socket, server_side=True)
        thread = Thread(target=server.serve_forever, args=(0.05,))
        thread.start()
        try:
            yield f"127.0.0.1:{server.server_port}", requests
        finally:
            server.shutdown()
            thread.join()


class Loopback(unittest.TestCase):
    def test_cli(self):
        fixtures = Path(__file__).parent / "fixtures"
        routes = {
            "/points/39.7456,-97.0892": (fixtures / "point_response.json").read_bytes(),
            "/gridpoints/TOP/32,81/forecast": (fixtures / "forecast_response.json").read_bytes(),
        }
        with serve(routes) as (host, requests):
            def cli(*args):
                requests.clear()
                if "--base-url" not in args:
                    args += ("--base-url", f"http://{host}")
                return subprocess.run(
                    [executable, *args],
                    capture_output=True, text=True, timeout=10,
                )

            for args, message in [
                (("alerts", "KS", "--bogus"), "Unknown option: --bogus"),
                (("alerts", "KS", "-x"), "Unknown option: -x"),
                (("alerts", "KS", "extra"), "Usage:"),
                (("current", "39", "-97", "extra"), "Usage:"),
                (("forecast", "39", "-97", "extra"), "Usage:"),
                (("alerts", "KS", "--base-url", ""), "Invalid --base-url value"),
                (("forecast", "39.7junk", "-97"), "Invalid coordinates"),
                (("current", "39", "-97.1junk"), "Invalid coordinates"),
                (("current", "invalid", "-97"), "Invalid argument:"),
            ]:
                with self.subTest(args=args):
                    result = cli(*args)
                    self.assertEqual(result.returncode, 1, result)
                    self.assertIn(message, result.stdout + result.stderr)
                    self.assertEqual(requests, [])

            result = cli("forecast", "39.7456", "-97.0892", "--periods", "1")
            self.assertEqual(result.returncode, 0, result)
            self.assertIn("Tonight: 59F", result.stdout)
            self.assertEqual(requests, list(routes))

    def test_https_redirect(self):
        tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        with TemporaryDirectory() as directory:
            subprocess.run(
                [openssl, "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1",
                 "-subj", "/CN=localhost", "-keyout", "key.pem", "-out", "cert.pem"],
                cwd=directory, check=True, timeout=15,
            )
            tls.load_cert_chain(Path(directory) / "cert.pem", Path(directory) / "key.pem")

        with serve({"/final": b"ok"}) as (http, hits):
            redirects = {"/secure": "/final", "/downgrade": f"http://{http}/final"}
            with serve({"/final": b"ok"}, redirects, tls) as (https, requests):
                for scheme in ("https", "HTTPS"):
                    with self.subTest(scheme=scheme):
                        hits.clear()
                        requests.clear()
                        result = subprocess.run([executable, f"{scheme}://{https}"], timeout=15)
                        self.assertEqual(hits, [])
                        self.assertEqual(requests, ["/secure", "/final", "/downgrade"])
                        self.assertEqual(result.returncode, 0)


if __name__ == "__main__":
    os.environ["NO_PROXY"] = os.environ["no_proxy"] = "127.0.0.1"
    executable = sys.argv[2]
    openssl = sys.argv[3] if len(sys.argv) > 3 else None
    unittest.main(argv=sys.argv[:2])
