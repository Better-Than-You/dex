# Design

## Recognizer
- One `SherpaOnnxOnlineRecognizer` (transducer: encoder/decoder/joiner + tokens, greedy search) lives on the `dex-asr` worker, the same as the offline recognizer did. One stream per utterance.
- Decoding happens in the existing 30 ms tick: accept the drained samples, then `while (IsOnlineStreamReady) Decode`. Partial = `GetOnlineStreamResult` text, emitted only when it changes.
- Finishing an utterance means 0.3 s of zero padding, then `InputFinished`, then decode until the stream is no longer ready, then emit the final text. The padding flushes the last chunk.
- Decode buckets and offline padding are removed: the online model always sees fixed chunk shapes.

## Modes
| Mode | Start | Segmenting | Final goes to |
|---|---|---|---|
| Push-to-talk | key down (pre-roll seeded) | key up + 160 ms tail | command engine |
| Hands-free | Silero VAD speech start | VAD speech end | command engine |
| Dictation | `DICTATE` toggle on | Silero VAD speech end (as hands-free), fresh stream per phrase | typed with `wtype` |

Dictation is separate from push-to-talk: `beginDictation`/`endDictation` on `ITranscriptProvider`, with default no-ops so the stub keeps compiling. While dictating, the hands-free VAD loop runs even in push-to-talk-only mode. Sherpa endpoint + `Reset` was tried first, but it dropped the words spoken just after each endpoint (audio accepted but not yet decoded). A fresh stream per VAD phrase, seeded with 600 ms of pre-roll and flushed at the end, loses nothing.

## Typing (stable words only)
Only endpointed segments are typed, so nothing is ever retyped or corrected. A space is appended between segments. `ActionDispatcher::typeText` runs `wtype -- <text>` and falls back to `ydotool type -- <text>`. The text goes in as an argument and never through a shell.

## Trade-offs
- Typing per phrase, not per word: it adds about 0.8 s of lag but nothing ever has to be backspaced. Typing word by word once the hypothesis is stable can come later.
- One model for commands too: this saves 630 MB compared with keeping Parakeet. Single-shot accuracy against Parakeet is still to be measured.
