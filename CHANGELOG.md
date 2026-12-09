# Changelog

All notable changes to Dex are documented in this file. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and versions follow
[Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- Push-to-talk (`[general] push_to_talk`, on in the shipped config): Dex
  listens only while a key is held and decodes as soon as it is released,
  without waiting for trailing silence. Bind `dex --send PTT_DOWN` and
  `dex --send PTT_UP`; on niri the toggle key works as tap to start, tap to
  finish. A press with no speech closes the pill quietly.
- A recognised command is shown in the pill for `[general] preview_ms`
  (700 ms by default, `0` to skip) before it runs, with a progress line;
  hiding, cancelling or pressing again in that time stops it. Commands you
  approved with Run are not previewed again.
- `dex --send <command>` writes one control-socket command and exits, and
  the socket accepts `PTT_DOWN`, `PTT_UP` and `PTT`.
- `[ui] theme` picks the pill palette: `blue` (Material 3 dark, default) or
  `terracotta` (warm).

### Changed

- The overlay is one capsule anchored to the bottom of the screen. It rises
  in, shows a scrolling waveform while you speak, ripples while Dex works,
  and morphs in place into the result, the run confirmation or the error.
- `[ui] anchor` now works and defaults to `bottom`; `margin` replaces
  `margin_top`, which is still read.
- Icons in the pill are drawn as vectors, so no icon font is needed.

- Default `commands.toml` now ships only compositor-independent rules (web
  search, open browser, open file manager, launch app). Personal and
  compositor-specific rules moved to `commands.example.toml`.
- Workspace switching works on Hyprland, niri and Sway via the new `when_env`
  rule field.
- Command `args` expand `$HOME` without a shell.

### Fixed

- `dex` and the tests start without `LD_LIBRARY_PATH` when llama.cpp lives
  in a non-system prefix such as `~/.local/lib`: the ggml libraries are now
  linked directly instead of relying on libllama's own RUNPATH.

- Web search opens Google's results page instead of its home page.
- The terminal no longer fills with FFmpeg, VDPAU and model-loading noise, or
  with output from the apps Dex launches.

## [1.0.0] - 2026-11-20

### Added

- Single-shot offline ASR: 16 kHz capture, Silero VAD and NVIDIA Parakeet TDT
  0.6B v2 INT8 recognition on a dedicated worker thread.
- Deterministic command routing from `commands.toml` with URL encoding and an
  explicit confirmation gate.
- Maths engine: scalars, vectors, `softmax`, `sigmoid`, `relu`, `exp` and
  symbolic differentiation, all with deterministic fallbacks.
- Optional on-demand `llama.cpp` maths/calculus translator with GBNF-constrained
  JSON and idle unload.
- Material Design 3 layer-shell overlay with a live audio-level pulse.
- Nine QtTest suites, GitHub Actions CI on every push and pull request, and
  automated releases on `v*` tags.

### Notes

- The deterministic pipeline works without `llama.cpp` and without the GGUF.
- Stub mode (`--stub`) needs no microphone or model bundle.
