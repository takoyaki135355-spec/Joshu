# Avatar pack builder

`build_avatar_pack.py` converts owner-exported PNG frames into the runtime
character pack used by the firmware:

- canvas: 240 × 240 (the GC9A01 native resolution)
- pixel format: little-endian RGB565, no header, row-major
- one directory per animation plus `manifest.json`

## Source layout

Export PNG frames from Krita into the repository's `images/avatar/` tree. The
tool maps these folder names:

```text
images/avatar/
├── startup/      (aliases: boot, bootimage, start)
├── idle/
├── sleep/
├── wake/         (alias: awake)
├── listening/
├── thinking/     (alias: think)
├── confused/     (alias: error)
├── privacy/      (aliases: mute, muted)
└── speaking/     (alias: speak)
```

Frames are sorted naturally (`frame_2.png` before `frame_10.png`) and written
as `frame_000.rgb565`, `frame_001.rgb565`, and so on.

## Run

```bash
cd code
python3 -m pip install Pillow
python3 tools/avatar_pack/build_avatar_pack.py
```

Output defaults to `code/generated/sdcard/joshu/character/`. Copy that tree to
the microSD card as `/joshu/character/` (the firmware mounts the card at
`/sdcard`, so the final path is `/sdcard/joshu/character/`).

Generated packs are intentionally ignored by Git (`.gitignore`). Keep the
original `.kra`/PNG art under `images/avatar/` as the source of truth.

## Validation rules

- Every PNG must be exactly 240 × 240. `--allow-resize` downscales instead,
  but the default is strict so art is never silently distorted.
- Alpha is composited onto black; the panel is RGB565 with no transparency.
- At least one animation folder with PNG frames is required.
- Unknown folder names fail loudly instead of being guessed.
- Frame counts and paths in the manifest match the files written.

If the card is missing or a frame is corrupt, the firmware renders generated
fallback expressions instead of crashing. This tool only prepares assets; it
does not upload them or touch an inserted card.
