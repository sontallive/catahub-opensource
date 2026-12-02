# CataHub — Open-Source CC BY-SA 3.0 Adaptations, Patches & Bridge Sources

**CataHub** is an independent, unofficial community launcher and iOS touch adaptation. It is not affiliated with, sponsored by, or endorsed by the CleverRaven (*Cataclysm: Dark Days Ahead*) or *Cataclysm: Bright Nights* teams.

This repository provides DRM-free, public access to all iOS runtime patches, C++/SDL bridge layers, touch-control adaptations, bundled color palettes, and lock metadata derived from upstream **CC BY-SA 3.0** projects bundled in CataHub.

## Bundled Upstream Versions (CataHub 1.0.0)

| Game | Version | Upstream Repository | Pinned Commit | License |
| --- | --- | --- | --- | --- |
| Cataclysm: Dark Days Ahead (CDDA) | `0.I-1` | https://github.com/CleverRaven/Cataclysm-DDA | `7b2efa5cea38e4d4d97dd0e63b28b9148623da59` | CC BY-SA 3.0 |
| Cataclysm: Bright Nights (CBN) | `0.13.0` (`v0.13.0`) | https://github.com/cataclysmbn/Cataclysm-BN | `e7b497637d452928ef1a9a77f175c5fd9c3fa75e` | CC BY-SA 3.0 |

## Repository Layout

- `cdda-0.I-1/` — iOS patches (`patches/0.I-1/*.patch`), auto-patch recipe (`engine_auto_patch.py`), SDL2 bridge (`bridge.cpp`, `include/`), `CMakeLists.txt`, and `engine.lock.json` for CDDA `0.I-1`.
- `cbn-0.13.0/` — iOS patches (`patches/*.patch`, `patches/0.13.0/*.patch`), SDL3 / Metal bridge (`bridge.cpp`, `cbn_ios_*.h`, `include/`), `CMakeLists.txt`, `exports.txt`, and `profile.json` for CBN `0.13.0`.
- `touch-and-palettes/` — Swift touch deflection/gesture adaptation (`TouchControls.swift`) and the five bundled 16-color JSON palettes (`ColorThemes/`) derived from Cataclysm: Dark Days Ahead `0.I-1`.
- `docs/` — Static pages for Privacy Policy and Support (published via GitHub Pages when enabled).

## Applying the Patches

1. Clone the upstream repository and check out the exact commit listed in `cdda-0.I-1/engine.lock.json` or `cbn-0.13.0/profile.json`.
2. Apply the patches in the order listed in the corresponding JSON file using `git apply` (patch paths are relative to each directory's `patches/` folder).
3. For CDDA `0.I-1`, also run `cdda-0.I-1/engine_auto_patch.py` on the patched tree as recorded in `autoPatches`.
4. Build with the accompanying `CMakeLists.txt`, bridge sources, and pinned SDL dependencies listed in the lock file.

## License

All patches and adaptations derived from *Cataclysm: Dark Days Ahead* and *Cataclysm: Bright Nights* in this repository are licensed under the **Creative Commons Attribution-ShareAlike 3.0 Unported (CC BY-SA 3.0)** license:

https://creativecommons.org/licenses/by-sa/3.0/

See [`LICENSE`](LICENSE) for details.

## Links

- Privacy Policy: https://sontallive.github.io/catahub-opensource/privacy.html
- Support & Feedback: https://sontallive.github.io/catahub-opensource/support.html (or [GitHub Issues](https://github.com/sontallive/catahub-opensource/issues))
