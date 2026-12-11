# Dex 2.0: decisions so far (handoff)

Date: 2026-12-11. Background and sources: `docs/research/live-transcription-options.md`.

## Scope
- Voice → text → **input** (typed into the focused app) **or command**. Live words are shown in the capsule while you speak.
- **Maths/calculus is parked.** Don't design for it now. The existing deterministic maths path must keep working.
- Live mode has its own **separate hotkey**. Push-to-talk stays for single-shot commands.
- Budget: Balanced, ~500 ms partials, <1.5 GB extra RSS. Laptop: 8-core Alder Lake-U, 15 GB RAM (~2.5 GB free), Intel iGPU, CPU only.

## Chosen stack: B (Nemotron only)
- Model: **NVIDIA Nemotron Speech Streaming EN 0.6B**, INT8, through the sherpa-onnx **OnlineRecognizer C API**.
  The INT8 package is dated 2026-04-25 and needs sherpa-onnx **≥ 1.13.4**; this is unverified in this repo, so check it first.
- It replaces Parakeet TDT v2 for the live path. Single-shot commands moving to Nemotron is part of B; benchmark that against Parakeet.
- Chunk ~560 ms (Balanced). Punctuation and casing are expected, but verify.
- Typing live: type only **stable** words, so nothing that gets typed is later revised. Typing tool: `wtype` (Hyprland, Sway, river, niri),
  `ydotool` as a fallback, `wl-copy` + paste as the simplest option.
- Commands run only on the **final** text, never on partials.

## Must change
- AGENTS.md, ARCHITECTURE.md and TESTING.md rules: "single-shot only, partials stay empty".
- `ITranscriptProvider` gets a live mode next to push-to-talk; AppController gets a live state; the capsule shows text.
- The `StubTranscriptProvider` / `--stub` path must keep working.

## Later / parked
- TTS ("Maya"): Kokoro-82M through sherpa-onnx behind `ISpeechSynthesizer`, with the mic muted while it speaks. CSM-1B is rejected on CPU.
- Maths SLM revisit.
- Fallback if B disappoints: C (Zipformer preview + Parakeet final; the model is already on disk).

## Workflow
- OpenSpec is initialised (`openspec/`). Next step: `/openspec-propose` for a change such as `add-live-transcription`.
- Run the `ponytail` skill (level **lite**) before any coding.
- Commits are authored by BetterThanYou with no AI attribution lines.
