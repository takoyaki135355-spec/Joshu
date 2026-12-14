# Generated files

`generated/` holds host-built artefacts that are **not** compiled into the
firmware:

- `sdcard/joshu/character/` — output of
  `tools/avatar_pack/build_avatar_pack.py`. Copy it to the microSD card.

The `generated/sdcard/` tree is ignored by Git because character art can be
large and every owner export differs. Regenerate it from the source drawings
instead of committing binaries.
