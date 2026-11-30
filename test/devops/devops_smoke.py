"""Loopback-only fixture. It exchanges frames and never starts a shell."""

from base64 import b64encode
from hashlib import sha1
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import subprocess
import sys
import threading


def main():
    status = []

    class Broker(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def do_GET(self):
            if (
                self.path != "/occupation/api/dev/shell/local-fixture"
                or self.headers.get("Authorization") != "Bearer " + "A" * 43
                or self.headers.get("Origin") is not None
                or self.headers.get("Upgrade", "").lower() != "websocket"
            ):
                self.send_error(401)
                return

            key = self.headers["Sec-WebSocket-Key"] + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
            self.send_response(101, "Switching Protocols")
            self.send_header("Upgrade", "websocket")
            self.send_header("Connection", "Upgrade")
            self.send_header("Sec-WebSocket-Accept", b64encode(sha1(key.encode("ascii")).digest()).decode("ascii"))
            self.end_headers()
            self.connection.settimeout(8)
            self.connection.sendall(b"\x82\x07Ready \xe2\x82\x02\x9c\x93")
            header = self.rfile.read(2)
            if len(header) != 2 or header[0] != 0x81 or not header[1] & 0x80:
                return

            mask = self.rfile.read(4)
            frame = self.rfile.read(header[1] & 0x7F)
            decoded = bytes(value ^ mask[index % 4] for index, value in enumerate(frame))
            if decoded != b"fixture input\r":
                return

            self.connection.sendall(b"\x82\x0eInput received")
            self.close_connection = True
            status.append(True)
            try:
                self.rfile.read(1)
            except ConnectionResetError:
                pass  # Local role revocation may abort the socket with a reset.

        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Broker) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            subprocess.run([Path(sys.argv[1]).resolve(strict=True), str(server.server_port)], check=True, timeout=20)
        finally:
            server.shutdown()

    if status != [True]:
        raise AssertionError("Loopback broker did not verify explicit terminal input")


if __name__ == "__main__":
    main()
