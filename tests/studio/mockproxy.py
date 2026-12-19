#!/usr/bin/env python3
"""A web proxy for tests/studio/run.sh (proxy.js) that answers every request itself, saying
what it was asked: {"via": "proxy", "method", "url", "auth"} (the Proxy-Authorization it got).
/secret/... wants a user and password (407 until Basic ada:pw comes).

  mockproxy.py PORTFILE     listens on 127.0.0.1 (a free port, written to PORTFILE)
"""
import base64, json, os, sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def answer(self):
        auth = self.headers.get("Proxy-Authorization", "")
        if "/secret" in self.path and auth != "Basic " + base64.b64encode(b"ada:pw").decode():
            self.send_response(407)
            self.send_header("Proxy-Authenticate", 'Basic realm="tests"')
            self.send_header("Content-Length", "0")
            self.end_headers()
            return
        n = int(self.headers.get("Content-Length") or 0)
        if n:
            self.rfile.read(n)
        data = json.dumps({"via": "proxy", "method": self.command, "url": self.path, "auth": auth}).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    do_GET = do_POST = answer

server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
with open(sys.argv[1] + ".tmp", "w") as f:
    f.write(str(server.server_address[1]))
os.replace(sys.argv[1] + ".tmp", sys.argv[1])
server.serve_forever()
