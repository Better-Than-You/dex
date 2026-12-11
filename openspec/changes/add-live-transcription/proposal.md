# Proposal

## Why

Dex only decodes after you stop talking (single-shot Parakeet), so the capsule shows a waveform and nothing else, and Dex cannot type into other apps. Plan B from `docs/research/dex2-decisions.md` makes Dex voice → text → **input or command**, with the words shown live.

## What Changes

- **BREAKING**: replace Parakeet TDT 0.6B v2 (offline) with NVIDIA Nemotron Speech Streaming EN 0.6B INT8, 560 ms chunks, through the sherpa-onnx online recognizer (sherpa-onnx 2.0.1 is installed, which is newer than the 1.13.4 minimum).
- Push-to-talk and hands-free VAD mode emit live partial text while you speak. Commands still run only on the final text.
- New **dictation** toggle (`DICTATE` IPC command and its own hotkey): each finished phrase is typed into the focused app, and the live words are shown in the capsule.
- The capsule's listening state shows the partial text under the waveform.
- Profile name `parakeet` becomes `nemotron`. `stub` is unchanged.

## Capabilities

### New Capabilities
- `streaming-asr`: live speech-to-text with partial and final transcripts for push-to-talk and hands-free modes.
- `live-dictation`: a toggled mode that types recognised phrases into the focused application.

### Modified Capabilities

## Impact

- `src/provider/` (SherpaTranscriptProvider, ModelLayout, ITranscriptProvider), `src/core/` (AppController, IpcServer, main), `src/engine/ActionDispatcher`, `qml/Main.qml`.
- Model download script and the model directory (Parakeet removed, Nemotron added, about 630 MB).
- New runtime dependency: `wtype`, with `ydotool` as a fallback, used only while dictating.
- Docs: AGENTS.md, ARCHITECTURE.md and TESTING.md drop the rule that partials stay empty.
