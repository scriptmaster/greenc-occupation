"""Start and close the native Windows workspace with its synthetic board."""

import argparse
from pathlib import Path
import struct
import subprocess
import tempfile


def main():
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path, nargs="?", default=root / "bin/occupation.exe")
    executable = parser.parse_args().executable.resolve()
    with tempfile.TemporaryDirectory(dir=root / "build") as directory:
        screenshot = Path(directory) / "native.bmp"
        subprocess.run((executable, "--smoke", screenshot),
                       check=True, timeout=20)
        with screenshot.open("rb") as image:
            header = image.read(54)
            width, height = struct.unpack_from("<ii", header, offset=18)
            if header[:2] != b"BM" or width < 300 or height > -200:
                raise RuntimeError("The workspace did not capture a complete client frame")
            pixel_offset, = struct.unpack_from("<I", header, offset=10)
            image.seek(pixel_offset + 4 * (width * 400 + 100))
            if width >= 1024 and height <= -768 and image.read(3) != b"\xf4\xf2\xf1":
                raise RuntimeError("The workspace fixture did not paint a task column")
        print(f"Native fullscreen startup, board paint, and shutdown passed at {width} × {-height}.")


if __name__ == "__main__":
    main()
