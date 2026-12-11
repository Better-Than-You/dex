# Tasks

## 1. Model

- [x] 1.1 Remove the Parakeet bundle and download Nemotron 560 ms INT8
- [x] 1.2 Confirm the installed sherpa-onnx is at least 1.13.4 (2.0.1)
- [x] 1.3 Point ModelLayout and download-models.sh at the Nemotron bundle and rename the profile to `nemotron`

## 2. Streaming provider

- [x] 2.1 Replace the offline recognizer with the online recognizer in SherpaWorker
- [x] 2.2 Emit partials for push-to-talk and hands-free mode, and finals at release or VAD end
- [x] 2.3 Add beginDictation/endDictation with VAD phrase segmentation

## 3. Dictation

- [x] 3.1 Add ActionDispatcher::typeText (wtype, then ydotool)
- [x] 3.2 Add the `DICTATE` IPC command and AppController dictation state that types finals
- [x] 3.3 Show partial text in the capsule's listening state

## 4. Verify

- [x] 4.1 Update tst_provider and tst_ipc; the full ctest suite passes
- [x] 4.2 End-to-end WAV check: transcript, RSS, partial latency
- [x] 4.3 Update AGENTS.md, ARCHITECTURE.md and TESTING.md
