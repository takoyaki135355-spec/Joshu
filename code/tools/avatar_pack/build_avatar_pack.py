#!/usr/bin/env python3
"""Build a Joshu character pack for the microSD card.

The project owner draws the character in Krita and exports PNG frames. This
tool validates the frames, converts them to little-endian RGB565, and writes a
manifest that the firmware parses at boot. It never modifies the source art.

Runtime layout produced by the tool::

    generated/sdcard/joshu/character/
    ├── manifest.json
    ├── startup/frame_000.rgb565
    ├── idle/frame_000.rgb565
    └── ...

Copy the generated tree to the card as ``/joshu/character/``. The firmware
mounts the card at ``/sdcard`` (see include/joshu/app_config.h), so the final
path is ``/sdcard/joshu/character``.
"""

from __future__ import annotations

import argparse
import json
import re
import struct
import sys
from pathlib import Path
from typing import Iterable

try:
    from PIL import Image
except ImportError:  # pragma: no cover - exercised only without Pillow
    Image = None  # type: ignore[assignment]

CANVAS = 240
SUPPORTED_STATES = (
    "startup",
    "idle",
    "sleep",
    "wake",
    "listening",
    "thinking",
    "confused",
    "privacy",
    "speaking",
)

# Export folder names the owner is likely to use.
STATE_ALIASES = {
    "boot": "startup",
    "bootimage": "startup",
    "start": "startup",
    "awake": "wake",
    "listening": "listening",
    "think": "thinking",
    "error": "confused",
    "mute": "privacy",
    "muted": "privacy",
    "speak": "speaking",
}

DEFAULT_FPS = {
    "startup": 8,
    "idle": 2,
    "sleep": 1,
    "wake": 8,
    "listening": 1,
    "thinking": 3,
    "confused": 1,
    "privacy": 1,
    "speaking": 4,
}

LOOPING = {"idle", "sleep", "listening", "thinking", "confused", "privacy", "speaking"}


class PackError(RuntimeError):
    pass


def normalise_state(folder_name: str) -> str:
    name = re.sub(r"[^a-z0-9]+", "", folder_name.lower())
    name = STATE_ALIASES.get(name, name)
    if name not in SUPPORTED_STATES:
        raise PackError(
            f"Unsupported animation folder '{folder_name}'. "
            f"Use one of: {', '.join(SUPPORTED_STATES)}"
        )
    return name


def natural_key(path: Path) -> list:
    return [int(part) if part.isdigit() else part.lower()
            for part in re.split(r"(\d+)", path.name)]


def frame_paths(folder: Path) -> list[Path]:
    return sorted(
        (p for p in folder.iterdir() if p.suffix.lower() == ".png" and p.is_file()),
        key=natural_key,
    )


def convert_frame(path: Path, allow_resize: bool) -> bytes:
    if Image is None:
        raise PackError("Pillow is required: python3 -m pip install Pillow")

    with Image.open(path) as image:
        image.load()
        if image.mode not in ("RGB", "RGBA"):
            image = image.convert("RGBA" if "A" in image.getbands() else "RGB")

        if image.size != (CANVAS, CANVAS):
            if not allow_resize:
                raise PackError(
                    f"{path}: expected {CANVAS}x{CANVAS}, found "
                    f"{image.width}x{image.height} (use --allow-resize to downscale)"
                )
            image = image.convert("RGBA").resize((CANVAS, CANVAS), Image.LANCZOS)

        if image.mode == "RGBA":
            # The panel has no alpha channel; composite onto black so dark
            # edges do not become fringes.
            background = Image.new("RGBA", image.size, (0, 0, 0, 255))
            image = Image.alpha_composite(background, image)
        image = image.convert("RGB")

        pixels = image.tobytes()
        output = bytearray(CANVAS * CANVAS * 2)
        offset = 0
        for index in range(0, len(pixels), 3):
            r, g, b = pixels[index], pixels[index + 1], pixels[index + 2]
            value = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
            struct.pack_into("<H", output, offset, value)
            offset += 2
        return bytes(output)


def build_manifest(animations: dict[str, dict]) -> dict:
    return {
        "version": 1,
        "canvas": {"width": CANVAS, "height": CANVAS},
        "pixel_format": "rgb565",
        "animations": animations,
    }


def discover(source: Path) -> Iterable[tuple[str, Path, list[Path]]]:
    if not source.is_dir():
        raise PackError(f"Source directory not found: {source}")
    found = False
    for folder in sorted(source.iterdir()):
        if not folder.is_dir():
            continue
        frames = frame_paths(folder)
        if not frames:
            continue
        found = True
        yield normalise_state(folder.name), folder, frames
    if not found:
        raise PackError(
            f"No PNG frames found under {source}. Export frames into folders "
            f"named after character states (e.g. idle/, thinking/)."
        )


def build_pack(source: Path, output: Path, allow_resize: bool, fps: int | None) -> dict:
    output.mkdir(parents=True, exist_ok=True)

    animations: dict[str, dict] = {}
    for state, folder, frames in discover(source):
        if state in animations:
            raise PackError(f"Duplicate animation '{state}' ({folder})")

        target_dir = output / state
        target_dir.mkdir(parents=True, exist_ok=True)

        # Remove stale frames from an earlier, longer export.
        for stale in target_dir.glob("frame_*.rgb565"):
            stale.unlink()

        for index, frame in enumerate(frames):
            (target_dir / f"frame_{index:03d}.rgb565").write_bytes(
                convert_frame(frame, allow_resize)
            )

        animations[state] = {
            "path": state,
            "frames": len(frames),
            "fps": fps if fps is not None else DEFAULT_FPS[state],
            "loop": state in LOOPING,
        }

    manifest = build_manifest(animations)
    (output / "manifest.json").write_text(
        json.dumps(manifest, indent=2) + "\n", encoding="utf-8"
    )
    return manifest


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    repo_code = Path(__file__).resolve().parents[2]
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument(
        "--source",
        type=Path,
        default=repo_code.parent / "images" / "avatar",
        help="directory of exported PNG state folders (default: repo images/avatar)",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=repo_code / "generated" / "sdcard" / "joshu" / "character",
        help="generated pack directory (default: code/generated/sdcard/joshu/character)",
    )
    parser.add_argument(
        "--allow-resize",
        action="store_true",
        help="downscale non-240x240 frames instead of failing validation",
    )
    parser.add_argument("--fps", type=int, help="override FPS for every animation")
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    if args.fps is not None and not 1 <= args.fps <= 60:
        print("error: --fps must be between 1 and 60", file=sys.stderr)
        return 2
    try:
        manifest = build_pack(args.source, args.output, args.allow_resize, args.fps)
    except PackError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

    total = sum(item["frames"] for item in manifest["animations"].values())
    print(f"Wrote {total} frames for {len(manifest['animations'])} animations to {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
