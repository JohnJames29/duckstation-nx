## Switch candidate 1

This working branch retains DuckStation's PS1 core and Switch/deko3d backend and adds native controller pairing, orientation-aware input, persistent per-player/layout preferences and shared-installation HOME shortcuts.

The complete distribution places this repository in `duckstation/`, with `tools/` and `docs/` alongside it. From that distribution root:

```bash
bash tools/test-switch-policy.sh
bash tools/build-switch.sh
python tools/verify-candidate.py
```

Read `../docs/BUILD.md` for the pinned toolchain and offline source instructions, `../docs/INSTALL.md` for installation/forwarders, and `../docs/HARDWARE-TEST.md` for the pending hardware acceptance round. The source alone and a successful cross-build do not establish Switch gameplay compatibility.

Upstream Switch base: SumavisionQ5/duckstation-switch `b4474dfcb37b92f1db5581c2947ace5541816813`. Adaptation notes and licenses are in `../docs/ATTRIBUTION.md` and each dependency directory. The emulator is DuckStation; no PS2 emulation code was introduced.
