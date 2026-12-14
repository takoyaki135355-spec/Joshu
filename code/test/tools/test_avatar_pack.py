"""Tests for the host avatar pack builder."""

from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

CODE = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(CODE / "tools" / "avatar_pack"))

import build_avatar_pack as pack  # noqa: E402


class AvatarPackTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.source = self.root / "avatar"
        self.output = self.root / "out"
        self.source.mkdir()

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def write_frame(self, folder: str, name: str, color: tuple[int, int, int]) -> None:
        target = self.source / folder
        target.mkdir(exist_ok=True)
        Image.new("RGB", (pack.CANVAS, pack.CANVAS), color).save(target / name)

    def test_builds_manifest_and_rgb565_frames(self) -> None:
        self.write_frame("idle", "frame_1.png", (255, 0, 0))
        self.write_frame("idle", "frame_2.png", (0, 255, 0))
        self.write_frame("boot", "frame_0.png", (0, 0, 255))

        manifest = pack.build_pack(self.source, self.output, False, None)

        self.assertEqual(manifest["pixel_format"], "rgb565")
        self.assertEqual(manifest["canvas"], {"width": 240, "height": 240})
        self.assertEqual(manifest["animations"]["startup"]["frames"], 1)
        self.assertEqual(manifest["animations"]["idle"]["frames"], 2)
        self.assertTrue(manifest["animations"]["idle"]["loop"])

        idle = self.output / "idle"
        first = (idle / "frame_000.rgb565").read_bytes()
        self.assertEqual(len(first), pack.CANVAS * pack.CANVAS * 2)
        # Pure red in little-endian RGB565 is 0xF800.
        self.assertEqual(first[:2], b"\x00\xf8")

        on_disk = json.loads((self.output / "manifest.json").read_text())
        self.assertEqual(on_disk, manifest)

    def test_rejects_wrong_size_by_default(self) -> None:
        target = self.source / "idle"
        target.mkdir()
        Image.new("RGB", (100, 100), (0, 0, 0)).save(target / "frame_0.png")
        with self.assertRaises(pack.PackError):
            pack.build_pack(self.source, self.output, False, None)

    def test_allows_resize_when_requested(self) -> None:
        target = self.source / "thinking"
        target.mkdir()
        Image.new("RGB", (100, 100), (0, 0, 0)).save(target / "frame_0.png")
        manifest = pack.build_pack(self.source, self.output, True, None)
        self.assertEqual(manifest["animations"]["thinking"]["frames"], 1)

    def test_rejects_unknown_folder(self) -> None:
        self.write_frame("dancing", "frame_0.png", (0, 0, 0))
        with self.assertRaises(pack.PackError):
            pack.build_pack(self.source, self.output, False, None)

    def test_empty_source_fails(self) -> None:
        with self.assertRaises(pack.PackError):
            pack.build_pack(self.source, self.output, False, None)


if __name__ == "__main__":
    unittest.main()
