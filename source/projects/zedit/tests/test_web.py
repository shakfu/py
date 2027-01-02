"""zedit_web.c over HTTP. Usage: test_web.py TEST_SERVER WEBROOT"""

import http.client
import json
import re
import signal
import subprocess
import sys
import unittest
from urllib.parse import urlsplit

SERVER, WEBROOT = sys.argv[1:3]
API = ("/api/code/save", "/api/code/run", "/api/repl/send")


class Server:
    def __init__(self):
        self.proc = subprocess.Popen([SERVER, WEBROOT], stdout=subprocess.PIPE, text=True)
        line = self.proc.stdout.readline()
        while line and not line.startswith("open "):
            line = self.proc.stdout.readline()
        url = urlsplit(line.split()[1])
        self.host, self.port = url.hostname, url.port
        self.code = url.fragment.removeprefix("code=")
        status, text = self.login(self.code)
        assert status == 200, text
        self.token = json.loads(text.partition("\n\n")[2])["token"]

    def request(self, method, path, body=None, **headers):
        conn = http.client.HTTPConnection(self.host, self.port, timeout=10)
        try:
            conn.request(method, path, body, {k.replace("_", "-"): v for k, v in headers.items()})
            resp = conn.getresponse()
            return resp.status, str(resp.headers) + resp.read().decode()
        finally:
            conn.close()

    def login(self, code, **headers):
        return self.request("POST", "/api/login", json.dumps({"code": code}), **headers)

    def run(self, path, code, **headers):
        headers.setdefault("Authorization", f"Bearer {self.token}")
        return self.request("POST", path, json.dumps({"content": code}), **headers)

    def stop(self):
        self.proc.send_signal(signal.SIGTERM)
        self.proc.communicate(timeout=10)
        return self.proc.returncode


class TestWeb(unittest.TestCase):
    def setUp(self):
        self.srv = Server()
        self.addCleanup(self.srv.stop)

    def output(self, path, code):
        status, text = self.srv.run(path, code)
        self.assertEqual(status, 200)
        return json.loads(text.partition("\n\n")[2])["output"]

    def test_page_files(self):
        status, page = self.srv.request("GET", "/")
        self.assertEqual(status, 200)
        files = re.findall(r'<(?:script|link)[^>]*?(?:src|href)="(?!https?:|//)([^"]+)"', page)
        self.assertIn("js/editor.min.js", files)
        for name in files:
            with self.subTest(name):
                self.assertEqual(self.srv.request("GET", "/" + name)[0], 200)

    def test_token_needs_a_login_code(self):
        self.assertEqual(len(self.srv.token), 64)
        for method in ("GET", "POST"):
            for path in ("/", "/index.html", "/api/auth", "/api/login", *API):
                with self.subTest(method=method, path=path):
                    self.assertNotIn(self.srv.token, self.srv.request(method, path)[1])
        self.assertEqual(self.srv.request("GET", "/api/auth")[0], 404)

    def test_login_refuses_other_codes(self):
        for code in (self.srv.code, self.srv.token, "0" * 64, "", None, 1):
            with self.subTest(code=code):
                status, text = self.srv.login(code)
                self.assertEqual(status, 403)
                self.assertNotIn(self.srv.token, text)

    def test_page_is_public(self):
        status, text = self.srv.request("GET", "/")
        self.assertEqual(status, 200)
        self.assertIn("editor.min.js", text)

    def test_api_needs_the_token(self):
        marker = "ran = 1"
        for path in API:
            for auth in ("", "Bearer ", "Bearer " + "0" * 64, self.srv.token):
                with self.subTest(path=path, auth=auth):
                    self.assertEqual(self.srv.run(path, marker, Authorization=auth)[0], 401)
            self.assertEqual(self.srv.request("POST", path, '{"content": "ran = 1"}')[0], 401)
        self.assertEqual(self.output("/api/repl/send", "'ran' in globals()"), "False\n")

    def test_other_sites_are_refused_even_with_the_token(self):
        for headers in ({"Origin": "https://example.com"}, {"Host": "example.com"}):
            with self.subTest(headers=headers):
                self.assertEqual(self.srv.run("/api/code/run", "1", **headers)[0], 403)

    def test_runs_code_in_one_namespace(self):
        self.assertEqual(self.output("/api/code/run", "def f(x):\n    return x + 1\nprint('\"\\u00e9')"), '"\u00e9\n')
        self.assertEqual(self.output("/api/repl/send", "f(1)"), "2\n")
        self.assertEqual(self.output("/api/code/save", "f(1)"), "")

    def test_malformed_body(self):
        auth = {"Authorization": f"Bearer {self.srv.token}"}
        for body in ("", "{", "[]", "{}", '{"content": 1}', '{"content": "a\\u0000b"}'):
            with self.subTest(body=body):
                self.assertEqual(self.srv.request("POST", "/api/code/run", body, **auth)[0], 400)

    def test_two_servers(self):
        other = Server()
        self.addCleanup(other.stop)
        self.assertNotEqual(other.port, self.srv.port)
        status, _ = other.run("/api/code/run", "1", Authorization=f"Bearer {self.srv.token}")
        self.assertEqual(status, 401)

    def test_stops_on_signal(self):
        srv = Server()
        self.assertEqual(srv.stop(), 0)


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
