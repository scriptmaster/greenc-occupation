"""Exercise the native browser with an ephemeral loopback site and isolated profile."""

from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import subprocess
import sys
import threading
import uuid

from PIL import Image


def main():
    executable = Path(sys.argv[1]).resolve(strict=True)
    output = Path(sys.argv[2]).resolve()
    profile = executable.parent / ("fixture-profile-" + uuid.uuid4().hex)
    served = []
    fixtures = {
        "/one.html": b"""<html><title>First tab</title><body>First fixture<script>
            setTimeout(() => window.open('/popup.html', 'fixture',
                'width=420,height=280'), 350);
        </script></body></html>""",
        "/two.html": b"<html><title>Second page</title><body>Second fixture</body></html>",
        "/other.html": b"<html><title>Background tab</title><body>Background fixture</body></html>",
        "/popup.html": b"<html><title>Popup</title><body>Unexpected separate popup</body></html>",
    }

    class Fixture(BaseHTTPRequestHandler):
        def do_GET(self):
            body = fixtures.get(self.path)
            if body is None:
                self.send_error(404)
                return

            served.append(self.path)
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def log_message(self, *_):
            pass

    with ThreadingHTTPServer(("127.0.0.1", 0), Fixture) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            origin = f"http://127.0.0.1:{server.server_port}"
            subprocess.run([executable, profile, origin, output], check=True, timeout=32)
        finally:
            server.shutdown()

    expected = {"/one.html", "/two.html", "/other.html"}
    if not expected <= set(served) or "/popup.html" in served:
        raise AssertionError(served)
    with Image.open(output) as image:
        if image.size != (1920, 958):
            raise AssertionError(f"Unexpected viewport size: {image.size}")
        pixel = image.convert("RGB").getpixel((image.width // 2, image.height // 2))
        if pixel != (35, 196, 167):
            raise AssertionError(f"Expected rendered inline fixture color, got {pixel}")
        print(f"Verified {image.width} × {image.height} native WebView2 viewport")
    print("Fixture HTTP requests:", served)


if __name__ == "__main__":
    main()
