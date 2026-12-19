#!/usr/bin/env python3
"""tests/studio/run.sh: a server that tells (live.js), standard library only.

  /events          server-sent events: a comment, "hello" (JSON, id 1), a "price"
                   event over two data lines (id 2), retry: 200, then the connection
                   drops; asked again it starts after Last-Event-ID ("again", id 3),
                   then 204: no more
  /events/key      401 unless X-Key: k1
  /ws              WebSocket: says {"hello": "<protocol>"} when opened, echoes text
                   back as {"echo": text}; "bye" closes (1000, "done"); "drop" drops
                   the connection (the app connects again)
  /log             how many times each was opened, Last-Event-IDs, headers seen

Prints its port to the file named first.
"""
import base64, hashlib, json, socket, struct, sys, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

LOG = {"events": 0, "lastIds": [], "ws": 0, "wsKey": [], "protocols": []}

class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def stream(self, text):
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Content-Length", str(len(text.encode())))
        self.send_header("Connection", "close")
        self.end_headers()
        self.wfile.write(text.encode())
        self.wfile.flush()
        self.close_connection = True

    def do_GET(self):
        if self.path == "/log":
            body = json.dumps(LOG).encode()
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        if self.path == "/events/key":
            if self.headers.get("X-Key") != "k1":
                self.send_response(401)
                self.send_header("Content-Length", "0")
                self.end_headers()
                return
            self.stream("data: let in\n\n")
            return
        if self.path == "/events":
            LOG["events"] += 1
            last = self.headers.get("Last-Event-ID")
            LOG["lastIds"].append(last)
            if last is None:
                self.stream(": keeping the line open\n\nretry: 200\nid: 1\ndata: {\"hello\": \"there\"}\n\n"
                            "event: price\nid: 2\ndata: tea\ndata: 2.50\n\n")
            elif last == "2":
                self.stream("id: 3\ndata: again\n\n")
            else:
                self.send_response(204)
                self.send_header("Content-Length", "0")
                self.end_headers()
            return
        if self.path == "/ws" and self.headers.get("Upgrade", "").lower() == "websocket":
            self.websocket()
            return
        self.send_response(404)
        self.send_header("Content-Length", "0")
        self.end_headers()

    def websocket(self):
        LOG["ws"] += 1
        LOG["wsKey"].append(self.headers.get("X-Key"))
        proto = self.headers.get("Sec-WebSocket-Protocol", "")
        LOG["protocols"].append(proto)
        accept = base64.b64encode(hashlib.sha1((self.headers["Sec-WebSocket-Key"]
                 + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()
        self.send_response(101)
        self.send_header("Upgrade", "websocket")
        self.send_header("Connection", "Upgrade")
        self.send_header("Sec-WebSocket-Accept", accept)
        chosen = proto.split(",")[0].strip()
        if chosen:
            self.send_header("Sec-WebSocket-Protocol", chosen)
        self.end_headers()
        self.wfile.flush()
        sock = self.connection
        self.close_connection = True

        def send(opcode, payload):
            head = bytes([0x80 | opcode])
            n = len(payload)
            head += bytes([n]) if n < 126 else bytes([126]) + struct.pack("!H", n)
            sock.sendall(head + payload)

        def recv():
            def exactly(n):
                b = b""
                while len(b) < n:
                    c = self.rfile.read(n - len(b))
                    if not c:
                        raise EOFError
                    b += c
                return b
            h = exactly(2)
            op, n = h[0] & 0x0F, h[1] & 0x7F
            if n == 126:
                n = struct.unpack("!H", exactly(2))[0]
            elif n == 127:
                n = struct.unpack("!Q", exactly(8))[0]
            mask = exactly(4) if h[1] & 0x80 else b"\0\0\0\0"
            data = bytes(b ^ mask[i % 4] for i, b in enumerate(exactly(n)))
            return op, data

        send(1, json.dumps({"hello": chosen}).encode())
        try:
            while True:
                op, data = recv()
                if op == 8:
                    send(8, data[:2])
                    return
                if op == 9:
                    send(10, data)
                    continue
                text = data.decode()
                if text == "bye":
                    send(8, struct.pack("!H", 1000) + b"done")
                    recv()
                    return
                if text == "drop":
                    sock.shutdown(socket.SHUT_RDWR)
                    return
                send(1, json.dumps({"echo": text}).encode())
        except (EOFError, OSError):
            return


server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
with open(sys.argv[1], "w") as f:
    f.write(str(server.server_address[1]))
server.serve_forever()
