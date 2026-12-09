# UI & Material Design 3 Specification (Hyprland)

## 1. Layer-Shell Window Configuration
Configure `LayerShellQt::Window::get(window)` on the root `QQuickWindow`:
- **Layer:** `LayerShellQt::Window::LayerOverlay`
- **Anchors:** `AnchorBottom` by default, `AnchorTop` when `[ui] anchor = "top"`
  (centered horizontally, margin on that edge = `config.ui.margin`; the old
  `margin_top` key is still read)
- **Exclusive Zone:** `-1`
- **Keyboard Interactivity:**
  - `KeyboardInteractivityNone` during passive listening / status feedback (never steals focus).
  - Dynamically switch to `KeyboardInteractivityOnDemand` when `state == State.Confirming` so `Enter` confirms and `Esc` cancels.

### Hyprland layer rules

Dex's layer-shell window uses the scope `dex`. Hyprland composites blur and
shadows behind layer surfaces by default; for a rounded pill that produces a
rectangular blur/shadow halo outside the corners. Add this to
`~/.config/hypr/hyprland.conf` (or a sourced config) and reload Hyprland:

```ini
layerrule = noblur, dex
layerrule = noshadow, dex
layerrule = noanim, dex
```

The `dex` scope must match `layer->setScope("dex")` in `src/main.cpp`. The rules
remove only the compositor's outer rectangle; the Material 3 card keeps its own
surface colour and outline.

## 2. Tokens (`qml/Theme.qml`)
`pragma Singleton` `QtObject` with two palettes behind one set of token names,
chosen by `[ui] theme`:
- `blue` (default): Material Design 3 dark tonal palette (`primary` `#ADC6FF`,
  `surfaceContainerHigh` `#1E1F25`).
- `terracotta`: warm dark field (`primary` `#E2885A`, `surfaceContainerHigh`
  `#231B15`).
Pill-specific tokens: `pillSurface`, `pillBorder`, `pillHighlight`,
`pillShadow`, `barQuiet`. Motion: `durationFast` 120, `durationMedium` 220,
`durationSlow` 320, `durationMorph` 420 ms.

## 3. The capsule
One `pill` item in `Main.qml` draws every state. Its width, height and corner
radius animate (OutBack) between states; each state's content is a
`PillLayer` that fades and lifts in. The window keeps the last visible state
while the pill animates out, so hiding never flashes the waveform.
- **Enter/exit:** slides 26 px from the anchored edge, fades and scales
  0.94 → 1. Keep `layerrule = noanim, dex` so the compositor does not add its own.
- **Listening:** `Waveform.qml` only, no text, icon or timer. Every 52 ms the
  live `audioLevel` is pushed on the right and older samples scroll left.
  Bar height = gained level × sin^0.8 centre weight × per-sample jitter;
  below the silence floor bars clamp to 4 px dots in `barQuiet`. The shadow
  takes the accent colour and breathes with the level.
- **Processing:** bars collapse to dots and a ripple runs across them.
- **MathResult:** only the final result (mono, `fontLarge`), a `Copied` chip
  that pops in, a copy button when not yet copied and a close button.
- **Previewing:** `Title · detail` with a play icon and a 2 px progress line
  that fills over `previewMs`; then the command runs.
- **CommandExecuted:** same row; the play icon gives way to a check mark that
  draws itself in.
- **Confirming:** the pill grows upward into a card (`radiusCard`) with
  `Run <title>?`, the detail, `Cancel Esc` and a filled `Run Enter`.
- **Error:** `errorContainer` alert well, title and up to two lines of detail.
- Icons come from `Glyph.qml` (vector paths), not an icon font.

> QML parses `on<Capital>` identifiers as signal handlers, so the M3
> `onSurface` / `onPrimary` / ... tokens are exposed in `Theme.qml` with a
> `content*` prefix (e.g. `onSurfaceVariant` -> `contentSurfaceVariant`).
