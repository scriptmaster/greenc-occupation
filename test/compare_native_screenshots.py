"""Compare the native desktop captures against the archived WPF fixtures."""

import argparse
import hashlib
import json
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter


FRAME_NAMES = (
    "occupation-sprint-board.png",
    "occupation-sprint-backlog.png",
    "occupation-sprint-reports.png",
    "occupation-browser-light.png",
    "occupation-browser-dark.png",
    "occupation-engage-email.png",
    "occupation-engage-reminders.png",
    "occupation-journal.png",
    "occupation-timesheet.png",
    "occupation-calls-page.png",
    "occupation-settings.png",
)

BASELINE = Path(__file__).resolve().parents[1] / "archive" / "build-local" / "native-baseline"


def read_rgb(path):
    with Image.open(path) as image:
        rgba = image.convert("RGBA")
        # WPF's RGB screenshots have alpha 254 on a few GDI-antialiased glyph
        # pixels. Compare their stored colors and reject actual transparency.
        if rgba.getchannel("A").getextrema()[0] < 254:
            raise ValueError(f"{path.name} includes transparent pixels")
        return np.asarray(rgba.convert("RGB"), dtype=np.int16)


def edge_mask(rgb):
    """Return a narrow band around visible transitions to expose missed content."""
    mask = np.zeros(rgb.shape[:2], dtype=np.bool_)
    horizontal = np.any(np.abs(rgb[:, 1:] - rgb[:, :-1]) > 8, axis=2)
    vertical = np.any(np.abs(rgb[1:, :] - rgb[:-1, :]) > 8, axis=2)
    mask[:, 1:] |= horizontal
    mask[:, :-1] |= horizontal
    mask[1:, :] |= vertical
    mask[:-1, :] |= vertical
    return np.asarray(Image.fromarray(mask).convert("L").filter(ImageFilter.MaxFilter(5))) > 0


def percentage(mask):
    return float(np.mean(mask) * 100) if mask.size else None


def compare_frame(reference_path, candidate_path, diff_dir):
    reference = read_rgb(reference_path)
    candidate = read_rgb(candidate_path)
    if reference.shape != candidate.shape:
        raise ValueError(
            f"dimension mismatch: expected {reference.shape[1]}×{reference.shape[0]}, "
            f"got {candidate.shape[1]}×{candidate.shape[0]}"
        )

    delta = np.max(np.abs(reference - candidate), axis=2)
    exact = delta == 0
    edges = edge_mask(reference) | edge_mask(candidate)
    results = {
        "width": int(delta.shape[1]),
        "height": int(delta.shape[0]),
        "exact_percent": percentage(exact),
        "within_2_percent": percentage(delta <= 2),
        "edge_exact_percent": percentage(exact[edges]),
        "differing_pixels": int(np.count_nonzero(~exact)),
        "mean_max_channel_delta": float(np.mean(delta)),
        "reference_sha256": hashlib.sha256(reference_path.read_bytes()).hexdigest(),
        "candidate_sha256": hashlib.sha256(candidate_path.read_bytes()).hexdigest(),
    }
    if diff_dir:
        # Show the original page in grayscale, with all unequal pixels colored red.
        luminance = np.mean(reference, axis=2).astype(np.uint8)
        marked = np.repeat(luminance[:, :, None], 3, axis=2)
        marked[~exact] = (230, 28, 54)
        Image.fromarray(marked).save(diff_dir / reference_path.name)
    return results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("candidate", type=Path, help="Directory of native PNG captures")
    parser.add_argument("--reference", type=Path, default=BASELINE)
    parser.add_argument("--frame", choices=FRAME_NAMES, action="append", help="Select a frame for an individual iteration")
    parser.add_argument("--threshold", type=float, default=98.0, help="Required exact match percentage, exclusive")
    parser.add_argument("--json", type=Path, help="Write machine-readable scores")
    parser.add_argument("--diff-dir", type=Path, help="Write annotated difference PNGs")
    args = parser.parse_args()
    if not 0 <= args.threshold < 100:
        parser.error("--threshold must be at least zero and below 100")
    if args.diff_dir:
        args.diff_dir.mkdir(parents=True, exist_ok=True)

    frames = args.frame or FRAME_NAMES
    report = {"threshold_exclusive": args.threshold, "complete_reference_suite": args.frame is None, "frames": {}}
    for name in frames:
        try:
            result = compare_frame(args.reference / name, args.candidate / name, args.diff_dir)
            result["passed"] = result["exact_percent"] > args.threshold
            edge_score = result["edge_exact_percent"]
            edge = f"{edge_score:.3f}%" if edge_score is not None else "n/a"
            print(
                f"{name}  exact {result['exact_percent']:.4f}%  "
                f"±2 {result['within_2_percent']:.4f}%  edge exact {edge}  "
                f"{'PASS' if result['passed'] else 'FAIL'}"
            )
        except (OSError, ValueError) as error:
            result = {"passed": False, "error": str(error)}
            print(f"{name}  FAIL  {error}")
        report["frames"][name] = result

    report["passed"] = all(frame["passed"] for frame in report["frames"].values())
    if args.json:
        args.json.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
