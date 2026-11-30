"""Capture the native workspace renderer and optional actual WebView2 child surfaces."""

import argparse
from pathlib import Path
import subprocess
import tempfile

from PIL import Image

from compare_native_screenshots import FRAME_NAMES


WEB_VIEWS = {
    "browser-light": ("browser-viewport-1920x958.png", (0, 96), (1920, 958)),
    "calls-page": ("calls-signed-out-viewport-1854x981.png", (33, 66), (1854, 981)),
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--web-fixtures", type=Path)
    parser.add_argument("--frame", action="append", choices=FRAME_NAMES)
    args = parser.parse_args()
    exe = args.executable.resolve(strict=True)
    args.output.mkdir(parents=True, exist_ok=True)
    errors = []
    with tempfile.TemporaryDirectory(dir=args.output) as staging:
        for name in args.frame or FRAME_NAMES:
            scene = name.removeprefix("occupation-").removesuffix(".png")
            destination = args.output / name
            if destination.exists():
                destination.unlink()
            try:
                path = Path(staging).resolve() / "capture.bmp"
                subprocess.run((exe, "--capture", scene, path), check=True, timeout=20)
                with Image.open(path) as source:
                    frame = source.convert("RGB")
                if frame.size != (1920, 1080):
                    raise ValueError(f"unexpected native viewport {frame.size}")
                if scene in WEB_VIEWS:
                    if args.web_fixtures is None:
                        raise ValueError("actual WebView2 capture is needed")
                    child, position, expected = WEB_VIEWS[scene]
                    with Image.open(args.web_fixtures / child) as source:
                        if source.size != expected:
                            raise ValueError(f"child viewport {source.size} differs from {expected}")
                        frame.paste(source.convert("RGB"), position)
                frame.save(destination)
                print(f"Captured {name}")
            except (OSError, ValueError, subprocess.SubprocessError) as error:
                errors.append(name)
                print(f"Missing {name} ({error})")
    return 1 if errors else 0


if __name__ == "__main__":
    raise SystemExit(main())
