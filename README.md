<div align="center">

# Dex

**Say it. Dex does it.**<br>
An offline voice command launcher and spoken calculator for Wayland.<br>
Your speech is recognised on your own machine and never uploaded.

[Install](#install) · [Usage](#usage) · [Safety](#safety) · [How it works](#how-it-works) · [Configuration](#configuration) · [Contributing](#contributing)

[![CI](https://github.com/Better-Than-You/dex/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Better-Than-You/dex/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/Better-Than-You/dex?color=0a7bbb)](https://github.com/Better-Than-You/dex/releases/latest)
![Speech: on-device](https://img.shields.io/badge/speech-on--device-2ea44f)

![Arch Linux](https://img.shields.io/badge/Arch_Linux-1793D1?logo=archlinux&logoColor=white)
![Wayland](https://img.shields.io/badge/Wayland-FFBC00?logo=wayland&logoColor=black)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt-6.6%2B-41CD52?logo=qt&logoColor=white)
![CMake](https://img.shields.io/badge/CMake-3.21%2B-064F8C?logo=cmake&logoColor=white)

<!-- Hero image and demo video go here. -->

</div>

---

## What you can say

| You say | Dex does |
| :--- | :--- |
| *"search hyprland layer shell"* | Searches the web in your browser |
| *"open browser"* · *"open files"* | Opens your browser or file manager |
| *"launch firefox"* | Starts any program by name |
| *"sqrt 16 plus 2 power 3"* | Copies `12` to the clipboard |
| *"sigma function of ln2"* | Copies `0.666667` |
| *"half into y hat minus y whole square in respect to y hat"* | Differentiates it: `y_hat - y` |

Add your own commands in [one TOML file](#configuration).

## Highlights

| | |
| :--- | :--- |
| 🔒 **Local speech** | Silero VAD and NVIDIA Nemotron Speech Streaming run on your CPU |
| ⚡ **Rules first** | Desktop commands are plain regex matches, with no language model involved |
| 🧮 **Real maths** | Scalars, vectors, `softmax`, `sigmoid`, `relu` and symbolic derivatives |
| 🧠 **Optional small model** | Cleans up noisy maths speech, loads on demand and unloads when idle |
| 🎨 **Voice capsule** | A pill that rises from the bottom of the screen, draws your voice as a scrolling waveform and turns into the result |
| 🪟 **Layer-shell native** | Hyprland, niri, Sway, river and KDE Plasma (not GNOME) |

## Install

Dex is built from source. You need Arch Linux (or similar), a layer-shell
compositor and a microphone that supports 16 kHz mono.

**1. Install the packages**

```sh
sudo pacman -S --needed base-devel cmake ninja git curl \
  qt6-base qt6-declarative qt6-multimedia layer-shell-qt tomlplusplus wl-clipboard wtype
```

**2. Install [sherpa-onnx](https://github.com/k2-fsa/sherpa-onnx/releases) 1.13.4 or newer** (C API and ONNX Runtime), so that these exist:

```
/usr/local/include/sherpa-onnx/c-api/c-api.h
/usr/local/lib/libsherpa-onnx-c-api.so
```

**3. Clone, fetch the models and build**

```sh
git clone https://github.com/Better-Than-You/dex.git
cd dex
bash scripts/download-models.sh
cmake -B build -G Ninja
cmake --build build
./build/dex
```

<details>
<summary><b>Models, and the optional maths model</b></summary>
<br>

`scripts/download-models.sh` saves these to `~/.local/share/dex/models`:

| File | Purpose | Size |
| :--- | :--- | :--- |
| `silero_vad.onnx` | Detects when you start and stop talking | ~0.6 MB |
| `sherpa-onnx-nemotron-speech-streaming-en-0.6b-560ms-int8-2026-04-25` | Speech recognition | ~633 MB (465 MB download) |
| `Qwen3.5-0.8B-Q4_K_M.gguf` | Optional maths translator | ~510 MB |

Pass `--skip-slm` to leave out the maths model, or `--dir=/path` to store the
models elsewhere (then set `model_dir` in `config.toml`).

The maths model also needs [`llama.cpp`](https://github.com/ggml-org/llama.cpp)
(`llama.h` and `libllama.so`) at build time. Point CMake at it with
`-DLLAMA_CPP_ROOT=...` if it is not found. Without it, Dex builds and works
normally using the deterministic maths parser.

If the speech model is missing, Dex logs an error and starts in stub mode.

</details>

## Usage

Dex runs in the background with its overlay hidden. With push-to-talk
(`push_to_talk = true`, the shipped default) it only listens while you hold
a key, and decodes the moment you let go.

**Hold to talk** (compositors with release binds):

| Compositor | Example keybinding |
| :--- | :--- |
| Hyprland | `bind = SUPER SHIFT, D, exec, dex --send PTT_DOWN`<br>`bindr = SUPER SHIFT, D, exec, dex --send PTT_UP` |
| Sway | `bindsym $mod+Shift+d exec dex --send PTT_DOWN`<br>`bindsym --release $mod+Shift+d exec dex --send PTT_UP` |

**Tap to talk** (niri, or any single binding): tap once to start, tap again
to finish.

| Compositor | Example keybinding |
| :--- | :--- |
| niri | `Mod+Shift+D { spawn "pkill" "-USR1" "-x" "dex"; }` |
| Any | `dex --send PTT` |

With `push_to_talk = false`, Dex listens all the time and the same
`pkill -USR1 -x dex` binding toggles the overlay.

**Dictation** types what you say into the focused window, one finished phrase at
a time. Bind the `DICTATE` command to its own key; sending it again stops dictation.
Dictation never runs commands, and needs `wtype` (or `ydotool` as a fallback).

| Compositor | Example keybinding |
| :--- | :--- |
| Hyprland | `bind = SUPER, D, exec, printf 'DICTATE\n' \| socat - UNIX-CONNECT:$XDG_RUNTIME_DIR/dex.sock` |

When a command asks for confirmation, press **Enter** to run it or **Esc** to
cancel.

### Command line

```
dex [options]

-c, --config <path>     config.toml to load
    --commands <path>   commands.toml to load
    --socket <path>     control socket (default $XDG_RUNTIME_DIR/dex.sock)
-1, --one-shot          show now, handle one utterance, then exit
    --no-ipc            do not start the control socket
    --stub              type transcripts over the socket instead of speaking
    --send <command>    send one socket command to a running dex and exit
-h, --help              show help
-v, --version           show version
```

<details>
<summary><b>Control socket</b></summary>
<br>

Send newline-delimited commands to `$XDG_RUNTIME_DIR/dex.sock`:

```
SHOW | HIDE | TOGGLE | CONFIRM | CANCEL | QUIT
PTT_DOWN | PTT_UP | PTT          (push-to-talk press, release, tap)
DICTATE                          (toggle dictation)
PARTIAL:<text>
FINAL:<text>
SET_MODEL:nemotron|stub
```

You can try Dex without a microphone (this needs `socat`):

```sh
printf 'FINAL:minus 2 into l.n.e\n' | socat - UNIX-CONNECT:$XDG_RUNTIME_DIR/dex.sock
```

</details>

<details>
<summary><b>Hyprland layer rules</b></summary>
<br>

These stop Hyprland from drawing a rectangular blur or shadow behind the pill:

```ini
layerrule = noblur, dex
layerrule = noshadow, dex
layerrule = noanim, dex
```

</details>

## Safety

- **Speech stays local.** Recognition and maths run on your machine. A command
  you ask for, such as a web search, can of course use the network.
- **No shell by default.** Commands run directly. A rule only goes through
  `/bin/sh -c` if you set `shell = true`.
- **Confirm before running.** Set `confirm = true` on a rule, or
  `confirm_by_default = true` for all of them.
- **Know your rules.** The default `launch_app` rule starts any program whose
  name you say. Remove it or add `confirm = true` if you want to be stricter.

## How it works

```mermaid
flowchart LR
    mic([🎙️ Microphone]) --> vad[Silero VAD] --> asr[Nemotron ASR]
    asr --> router{Command rule?}
    router -->|yes| action([🚀 Run action])
    router -->|no| gate{Maths?}
    gate -->|yes| maths[Maths engine] --> clip([📋 Clipboard])
    gate -->|no| none([Ignore])
```

1. Audio is captured at 16 kHz and passed through a lock-free ring buffer.
2. Silero VAD finds the end of your sentence (or the key release, in push-to-talk).
3. Nemotron streams the speech in 560 ms chunks, so partial text appears as you
   talk. The final transcript comes when you finish.
4. Your command rules are checked first.
5. Otherwise, maths is evaluated or differentiated. The optional model may
   rewrite noisy speech first, and any failure falls back to the parser.

The core is C++20 and the interface is a thin QML view. Read more in
[Architecture](docs/ARCHITECTURE.md), [Engine spec](docs/SPEC_ENGINE.md) and
[UI spec](docs/UI_M3_SPEC.md).

## Configuration

Dex reads `~/.config/dex/config.toml` and `~/.config/dex/commands.toml`. If they
do not exist, it uses the copies in [`config/`](config/).

A command is a pattern and an action:

```toml
[[commands]]
name = "youtube_search"
patterns = ["^youtube (?<query>.+)$"]
type = "url"
exec = "$BROWSER"
args = ["https://www.youtube.com/results?search_query=%{query}"]
```

Rules are checked top to bottom and the first match wins, so keep them above the
generic `launch_app` rule. [`commands.example.toml`](config/commands.example.toml)
has ready-made rules for YouTube, a terminal and workspace switching on Hyprland,
niri and Sway.

<details>
<summary><b>Rule fields and settings</b></summary>
<br>

| Rule field | Meaning |
| :--- | :--- |
| `name` | Unique id |
| `patterns` | Qt regular expressions with named capture groups |
| `type` | `exec` (default) or `url`, which percent-encodes captured text |
| `exec`, `args` | Program and arguments; `%{name}` inserts a capture, `$HOME` your home folder |
| `confirm` | Overrides `confirm_by_default` |
| `when_env` | Rule is active only while this environment variable is set |
| `shell` | Run through `/bin/sh -c` (off by default) |

| `config.toml` section | Keys |
| :--- | :--- |
| `[general]` | `daemon`, `confirm_by_default`, `auto_hide_ms`, `push_to_talk`, `preview_ms` |
| `[asr]` | `provider`, `model_dir`, `vad_model`, `threads`, `silence_timeout_ms`, `vad_threshold` |
| `[math_slm]` | `enabled`, `model_path`, `threads`, `idle_unload_sec` |
| `[ui]` | `anchor` (`bottom` or `top`), `margin`, `width`, `theme` (`blue` or `terracotta`) |

</details>

## Contributing

`main` and `showcase` are protected: changes arrive as pull requests that pass
`build-and-test`.

```sh
cmake -B build -G Ninja -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure -LE live
```

`./build/tests/tst_live_input` uses the real microphone, so it is run by hand.
See [Testing](docs/TESTING.md) and [Releasing](docs/RELEASING.md).

<details>
<summary><b>Project layout and metrics</b></summary>
<br>

```
src/core/       config, app state, control socket
src/engine/     text normalising, routing, maths, calculus
src/provider/   audio capture, VAD, speech recognition
qml/            overlay interface
tests/          QtTest suites
```

| Metric (v1.0.0 plus unreleased changes) | Value |
| :--- | :--- |
| C++ source | 33 files, 5,065 lines |
| QML | 663 lines |
| Tests | 9 suites, 1,450 lines |

Regenerate with `bash scripts/project-metrics.sh`. Versions follow SemVer, with
[`VERSION`](VERSION) as the source of truth and changes listed in the
[changelog](CHANGELOG.md).

</details>
