# Live transcription and spoken results: options for Dex 2.0

Status: exploration, written before the OpenSpec change proposal. Nothing here is decided yet.
Date: 2026-12-11

## Decisions so far

| Topic | Decision |
| --- | --- |
| Live mode scope (now) | Show words in the capsule while you talk |
| Live mode scope (later) | System-wide dictation into the focused app (future feature) |
| Trigger | Separate hotkey; push-to-talk stays for single-shot commands |
| Budget | Balanced: about 500 ms partial latency, under ~1.5 GB extra RSS, 1–2 cores while talking |
| On release | The final text runs through the normal command pipeline (router, maths, SLM) |
| Maya | Sesame's Maya, used to speak results back (TTS only, no chat) |
| Spec workflow | OpenSpec, initialised in this repo |

## This machine (the budget everything is measured against)

- 8 cores (Alder Lake-U), 15 GB RAM with about 12 GB in use (~2.5 GB available when measured).
- Intel UHD integrated graphics only: no CUDA and no ROCm. Every model below has to run on the **CPU**.
- Today's Dex peaked at **~900 MB RSS** (measured `VmHWM` of the running daemon): Parakeet + Silero VAD.
  The Qwen maths SLM adds roughly 0.5–0.7 GB while it is loaded, then idle-unloads.
- Already on disk from earlier experiments: `sherpa-onnx-streaming-zipformer-en-20M-2023-02-17`
  (131 MB) and `sherpa-onnx-moonshine-base-en-quantized-2026-02-27` (135 MB, offline, not streaming).

## 1. Streaming ASR models that can run on a CPU

"Est." means my estimate from model size, not a measurement on this laptop. Before committing to a model,
benchmark the top two on this machine (see §5).

| # | Model | Params | Disk (INT8) | Est. RSS | Latency / chunk | Accuracy | sherpa-onnx C API | Punct. + case | Licence | Verdict for Dex |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 | **NVIDIA Nemotron Speech Streaming EN 0.6B** | 600M | ~632 MB | ~0.8–1.0 GB | Selectable: 80 / 160 / 560 / 1120 ms | Best open streaming EN: 7.16 % avg WER at 1.12 s chunk, 2.31 % LS-clean | **Yes** (INT8 package 2026-04-25; needs sherpa-onnx **≥ 1.13.4**) | Yes (per model card; verify) | NVIDIA Open Model Licence | Best quality. Same RAM class as Parakeet, so running both is heavy |
| 2 | NVIDIA Nemotron 3.5 ASR Streaming 0.6B (multilingual) | 600M | ~600 MB (INT4 export exists) | ~0.8 GB | Same chunk options | Good; NVIDIA says use #1 for English-only | **Unconfirmed** (only community INT4 ONNX) | Yes | NVIDIA Open Model Licence | Only worth it if you need languages other than English |
| 3 | NVIDIA Parakeet Realtime EOU 120M | 120M | ~120–150 MB | ~200–300 MB | 80–320 ms | Lower than #1 (no public WER found) | **Unconfirmed** (community ONNX exports with cache ports) | Likely no | NVIDIA Open Model Licence | Interesting: emits an **end-of-utterance token**, which could replace the silence timeout and fire commands sooner |
| 4 | Moonshine v2 Streaming (tiny 34M / small / medium 245M) | 34–245M | ~40–250 MB | ~100–400 MB | ~107 ms per chunk (medium, MacBook CPU, third-party figure) | Good for size; sliding-window encoder made for edge use | v2 runtime since 1.12.31; **streaming mode unconfirmed** | Yes | MIT (English) | Strong light option if sherpa's streaming path works |
| 5 | sherpa-onnx Streaming Zipformer EN (20M, or 70M 2023-06-26) | 20–70M | 40–130 MB | ~100–200 MB | ~160–320 ms | Weakest of the sherpa options; struggles with maths words and names | **Yes**, mature (OnlineRecognizer) | No | Apache-2.0 | Cheapest and already downloaded. Fine as a *preview* if Parakeet does the final |
| 6 | NeMo FastConformer Hybrid Large Streaming (CTC) | 114M | ~120 MB | ~200–250 MB | 80 / 480 / 1040 ms | Moderate (2023-era) | **Yes** (CTC exports) | Partial | CC-BY-4.0 | Superseded by #1 and #3 |
| 7 | Kyutai STT 1B (en/fr) | 1B | ~2 GB (bf16) | ~2.5 GB+ | Fixed 500 ms delay, semantic VAD | Very good, with punctuation | **No**: Rust/candle server, a separate process | Yes | CC-BY-4.0 | Too heavy for this laptop's CPU and RAM; also breaks the single-binary C++ stack |
| 8 | Simulated streaming with today's Parakeet TDT v2 | (same) | +0 | +0 at rest, **spikes** while decoding | Re-decode every ~500 ms | Best finals (it *is* the final model) | Yes (offline API) | Yes | CC-BY-4.0 | Cost grows with utterance length, and variable shapes bring back the ONNX arena bloat your AGENTS.md rule exists to prevent |
| 9 | Vosk / whisper.cpp `stream` | 40 MB–1.5 GB | — | — | — | Vosk weak; whisper.cpp stream is simulated and CPU-heavy | No (other libraries) | — | Apache / MIT | Not recommended: a second ASR runtime for no gain |

### Stacks (everything that is resident at once)

Baseline today = Parakeet + VAD ≈ **0.9 GB**, plus Qwen ≈ +0.6 GB while maths is loaded.

| Stack | What runs | Est. resident while live | Est. peak with maths SLM | CPU while talking | Fits "Balanced"? | Main catch |
|---|---|---|---|---|---|---|
| **A. Nemotron (live) + Parakeet (final)** | Two 0.6B models + VAD | ~1.8 GB | ~2.4 GB | 1–2 cores | **Borderline**. Only if Nemotron loads on hotkey and unloads when idle | You have ~2.5 GB free; a cold start (~1 s) on every first press |
| **B. Nemotron only** (replaces Parakeet) | One 0.6B model + VAD | ~0.9–1.0 GB | ~1.6 GB | 1–2 cores | **Yes** | Single-shot commands also move to Nemotron; finals may be slightly worse than Parakeet |
| **C. Zipformer (preview) + Parakeet (final)** | 20–70M + 0.6B + VAD | ~1.05 GB | ~1.7 GB | <1 core | **Yes** | Partials are rough and the text visibly "snaps" to Parakeet's final on release |
| **D. Moonshine v2 small/medium (preview) + Parakeet (final)** | ~100–250M + 0.6B | ~1.1–1.3 GB | ~1.9 GB | ~1 core | **Yes** | Streaming support in sherpa-onnx needs checking first |
| **E. Parakeet EOU 120M (preview + end-of-turn) + Parakeet (final)** | 120M + 0.6B | ~1.15 GB | ~1.8 GB | ~1 core | **Yes** | Probably needs a custom ONNX runtime path, which is more code |
| **F. Simulated Parakeet** | One model | ~0.9 GB + spikes | ~1.6 GB + spikes | 2–4 cores, growing | No | Breaks the zero-padding rule and grows quadratically |

My recommendation: **B** if Nemotron's finals hold up for your commands and maths (one model, same RAM as today,
best partials). Otherwise **C**: it is the cheapest, the model is already downloaded, and finals stay on Parakeet.
A is the "best of both", but this laptop is already at 12/15 GB.

## 2. Maya (Sesame) for speaking results back

What is actually available:

- **Maya herself is not open.** Sesame released only the base model **CSM-1B** (Apache-2.0, March 2025): a 1B
  Llama backbone, a small audio decoder and the Mimi codec. Maya is a fine-tuned CSM. The voice and the
  conversational brain stayed closed, and I found no larger open release since then.
- CSM-1B is **text-to-speech**, so it fits "speak results back" without a chat LLM. Dex's hard rule survives.
- Its reference implementation is **PyTorch + CUDA**. On this CPU-only laptop, expect it to be **much slower than
  real time** (several seconds of compute per second of speech) and to need ~3–5 GB of RAM. It is not in
  sherpa-onnx, so it would mean a Python sidecar process.
- To sound *like Maya* you would have to clone a voice from reference audio. Cloning someone's real voice
  without consent is a legal and ethical problem. Use your own voice or a consented or synthetic one.

CPU-friendly alternatives that run inside the **same sherpa-onnx C API** Dex already links:

| TTS | Size | CPU speed | Quality | Licence | Fit |
|---|---|---|---|---|---|
| **Kokoro-82M** | ~300 MB (multi-voice) | Faster than real time | Natural, many voices | Apache-2.0 | **Recommended** "Maya-like" voice for this laptop |
| Piper / VITS | 20–60 MB | Very fast | Decent, more robotic | MIT | Lowest overhead |
| Matcha-TTS | ~100 MB | Fast | Good | MIT/Apache | Middle ground |
| Sesame CSM-1B | ~2–4 GB | Slower than real time on CPU | Best conversational prosody | Apache-2.0 | Only on a machine with an NVIDIA GPU |

A possible path: build the **TTS interface** now (`ISpeechSynthesizer`, like `ITranscriptProvider`) with a
Kokoro backend, and keep CSM as an optional backend for a future GPU machine.

## 3. Trade-offs: what causes which problem

| Choice | Problem it causes | Mitigation |
|---|---|---|
| Two ASR models resident | RAM; this laptop is already at ~80 % used | Load the live model on hotkey and idle-unload it, like the Qwen SLM |
| Partials from a different model than the final | Text visibly changes on release | Style partials as tentative (dimmer) and animate the swap |
| Streaming decode while you talk | CPU contention with the GUI and the SLM load | Use a 560 ms chunk (Balanced), cap threads at 2 |
| Upgrading sherpa-onnx to ≥ 1.13.4 (needed for Nemotron) | C API changes, CMake find module, re-testing Parakeet | Pin the version in `download-models.sh` and FindSherpaOnnx |
| Running commands on partials (not planned) | "delete…" could fire before you finish | Rule: **commands run only on the final**; partials are display-only |
| A new hotkey and provider state | `ITranscriptProvider` gains a live mode; AppController gains a state | Add `beginLive()/endLive()` next to push-to-talk; keep the stub working |
| Current rules ("no partials", "single-shot only") | AGENTS.md, ARCHITECTURE.md and TESTING.md contradict the feature | Rewrite those sections in the OpenSpec change |
| Longer live sessions | The 15 s / 240000-sample cap and fixed buckets | A streaming recognizer has fixed chunk shapes (no bucket bloat); keep a session cap (e.g. 60 s) |
| Capsule showing text | Width and height animation with long text, waveform vs text layout | Show the last N words in one line with a fade on the left edge |
| **TTS speaking while the mic is open** | **Dex hears itself** and transcribes its own answer | Mute capture/VAD during playback (no AEC on Linux by default), or speak only when not listening |
| TTS latency | Spoken answers arrive after the visual one | Show the card first and speak in parallel; allow `Esc` to stop speech |
| Sesame CSM on CPU | Unusably slow; Python sidecar; more GBs | Kokoro now, CSM later behind the same interface |
| Licences | NVIDIA Open Model Licence vs Apache/MIT | Fine for personal use; check before redistributing models |

## 4. Open questions (to answer before the OpenSpec proposal)

1. **Model stack:** A, B, C, D or E? (Recommendation: benchmark B vs C, then pick.)
2. **Chunk size:** 160 ms (snappier, more CPU) or 560 ms (Balanced)?
3. **Partial styling:** show the last few words scrolling in the capsule, or full text wrapping into a card?
4. **Does single-shot push-to-talk stay on Parakeet** even if live mode uses another model?
5. **Live session cap:** 15 s like today, 60 s, or unlimited until release?
6. **TTS engine:** Kokoro now (recommended), Piper, or wait for a GPU for CSM?
7. **What gets spoken:** maths results only, command confirmations ("Opening Firefox"), errors, or all of them?
8. **Voice:** pick from Kokoro's stock voices, or clone your own?
9. **Self-hearing:** mute the mic while Dex speaks (simple), or try echo cancellation (PipeWire `echo-cancel` module)?
10. **Config shape:** `[live]` and `[tts]` sections in config.toml, with `enabled` flags defaulting to off?
11. **Version:** call this Dex 2.0.0 (breaking AGENTS.md rules, new hotkey), or 1.1.0?

## 5. Suggested benchmark before deciding

Run each candidate for the same 10 spoken commands (including maths, like "minus 2 into l.n.e") with `tst_live_input`-
style logging and record: peak RSS (`VmHWM`), CPU % while talking, time from end-of-speech to final text, and
word errors on the maths vocabulary. B vs C is the comparison that matters.

## 6. Council verdict (2026-12-11)

Four advisors (Pragmatist, Skeptic, Quality advocate, Devil's advocate) each scored the stacks from 1 to 10 for
accuracy, RAM fit, CPU, latency, effort and risk. For effort and risk, 10 means least effort and safest. The table
shows the mean of the four advisors.

| Stack | Accuracy | RAM fit | CPU | Latency | Effort | Risk | Total /60 |
|---|---|---|---|---|---|---|---|
| **C** Zipformer + Parakeet | 5.3 | 8.0 | 8.5 | 6.5 | 8.0 | 8.3 | **44.5** |
| B Nemotron only | 7.8 | 7.3 | 5.8 | 8.0 | 5.0 | 4.8 | 38.5 |
| D Moonshine v2 + Parakeet | 6.5 | 7.8 | 7.3 | 7.3 | 4.3 | 3.5 | 36.5 |
| E Parakeet EOU + Parakeet | 5.8 | 7.8 | 7.5 | 8.3 | 3.0 | 3.0 | 35.3 |
| A Nemotron + Parakeet | 9.0 | 3.3 | 4.5 | 7.8 | 4.3 | 4.3 | 33.0 |

Round 1 votes: C ×3 (Pragmatist, Skeptic, Devil's advocate) and A ×1 (Quality advocate).
After the rebuttal round all four agreed on a phased plan:

1. **Phase 1: C.** Zipformer preview (already on disk, no sherpa upgrade) with Parakeet finals unchanged. Build the
   reusable parts: ring-buffer fan-out to two consumers, an `IStreamingRecognizer` interface, a live state in
   AppController, the capsule text layout and the hotkey. Partials are dimmed and display-only; commands run on
   the final.
2. **Spike in parallel:** Nemotron on this laptop: maths-vocabulary WER, peak RSS with Qwen loaded, and whether
   sherpa-onnx >= 1.13.4 builds with the current C API while the Parakeet tests still pass.
3. **Phase 2: Nemotron preview** (A loaded on the hotkey, idle-unloaded) once the spike passes. Collapse to B only if
   Nemotron's finals match Parakeet on maths. Nemotron (punctuation and case) is the prerequisite for dictation.
4. **TTS:** Kokoro-82M behind `ISpeechSynthesizer`, mic muted while speaking (plus a ~300 ms tail), no TTS during an
   active PTT or live session. Reject CSM-1B on this hardware.

Dissent recorded: the Devil's advocate argued that live words add little for 2–5 s commands, and suggested a
"fake-live" typewriter reveal of the Parakeet final as phase 0. The Quality advocate countered that it can't
supply punctuation for dictation.

## 7. Re-scope: no maths, voice → text → input or command (2026-12-11)

The maths and calculus path is parked (the user will revisit it later). The new scope is: speak, see the words live,
and on release the text is either **typed into the focused app (input)** or **run as a command**.

What changes:

- **The Qwen SLM drops out of the peak.** That frees about 0.6 GB, so A peaks at about 1.8 GB instead of 2.4 GB.
  It is still tight against ~2.5 GB free, but no longer over.
- **"Mis-hears ln / sigmoid / y hat" no longer counts against C or B.** Plain English words are what every
  model is trained on.
- **Input needs punctuation and casing.** Zipformer has neither, Parakeet and Nemotron have both. This matters
  only if text is typed *while you speak*. If it is typed *on release*, the typed text comes from the final model.

Revised scores (my adjustment of the council means for the new scope, not a new council run):

| Stack | Accuracy | RAM fit | CPU | Latency | Effort | Risk | Total /60 | Can type live? |
|---|---|---|---|---|---|---|---|---|
| C Zipformer preview + Parakeet final | 6.0 | 8.5 | 8.5 | 6.5 | 8.0 | 8.3 | **45.8** | No (no punctuation) |
| B Nemotron only | 8.5 | 8.0 | 5.8 | 8.0 | 5.5 | 5.5 | **41.3** | **Yes** |
| A Nemotron live + Parakeet final | 9.0 | 5.0 | 4.5 | 7.8 | 4.3 | 5.0 | 35.6 | Yes |

The decision now hinges on one question: **when does "input" type the text?**

- **On release:** C still wins. It is the cheapest, the model is already on disk, and the typed text is Parakeet's
  punctuated final.
- **While you speak (live typing):** B wins. It is one model with punctuation, about the same RAM as today, and the
  partials are good enough to type. The price is the sherpa-onnx >= 1.13.4 upgrade and moving single-shot
  commands off Parakeet. Live typing also needs a rule for corrections: a typed partial that the model later
  revises has to be backspaced. Typing only *stable* words avoids that.

Typing into apps on Wayland: `wtype` (virtual-keyboard protocol; works on Hyprland, Sway, river and niri, but not
on GNOME/KDE without extra setup) or `ydotool` (uinput; works everywhere but needs a daemon and uinput
permission). A clipboard paste (`wl-copy` + Ctrl+V) is the simplest fallback.

## Sources

- [Nemotron Speech Streaming EN 0.6B, model card](https://huggingface.co/nvidia/nemotron-speech-streaming-en-0.6b)
- [Nemotron 3.5 ASR Streaming 0.6B](https://huggingface.co/nvidia/nemotron-3.5-asr-streaming-0.6b)
- [sherpa-onnx C API: online ASR (Nemotron entry)](https://k2-fsa.github.io/sherpa/onnx/c-api/html/online_asr.html)
- [OpenWhispr: shipping Nemotron streaming on CPU (sherpa-onnx ≥ 1.13.4)](https://openwhispr.com/blog/local-streaming-speech-to-text)
- [Microsoft, "Pushing the Limits of On-Device Streaming ASR" (arXiv 2604.14493)](https://arxiv.org/html/2604.14493v2)
- [Parakeet Realtime EOU 120M](https://huggingface.co/nvidia/parakeet_realtime_eou_120m-v1)
- [Moonshine v2 paper (arXiv 2602.12241)](https://arxiv.org/html/2602.12241)
- [Moonshine streaming medium, CPU timing (third-party)](https://mixpeek.com/model/usefulsensors/moonshine-streaming-medium.md)
- [sherpa-onnx changelog (Moonshine v2 runtime, 1.12.31)](https://pub.dev/packages/sherpa_onnx/changelog)
- [Kyutai STT](https://kyutai.org/2025/06/19/stt-open-source.html)
- [TechCrunch: Sesame open-sources CSM-1B](https://techcrunch.com/2025/03/13/sesame-the-startup-behind-the-viral-virtual-assistant-maya-open-sources-its-base-ai-model)
- [The Decoder: CSM-1B release](https://the-decoder.com/sesame-releases-csm-1b-ai-voice-generator-as-open-source/)
