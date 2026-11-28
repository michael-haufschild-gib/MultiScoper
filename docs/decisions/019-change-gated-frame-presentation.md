# ADR-019: Change-Gated Frame Presentation

## Status

Accepted. Supersedes the signal gate of [ADR-014](014-signal-gated-gl-repainting.md);
its rule against continuous repainting stands and is restated here.

## Context

ADR-014 gated GL redraws on `peak > 1e-4` plus a 0.5 s tail, and told every
scene-changing UI action to call `forceRepaint()`. Two facts defeated it:

1. **Every JUCE `repaint()` inside a GPU editor schedules a GL frame.** The
   OpenGL context paints the editor's component tree, so it installs itself as
   the editor's cached image and any invalidated region triggers a redraw
   (`juce::OpenGLContext::CachedImage::invalidate`). Each `WaveformComponent`
   ran its own `VBlankAttachment` that processed audio, rebuilt two
   `juce::Path`s and called `repaint()` on every display refresh, so the GL
   scene redrew at the display rate whatever the signal gate said.
2. **Audio was processed twice per frame in GPU mode** (the VBlank and the
   editor timer), and in software mode every pane, header and overlay
   repainted on every 60 Hz tick on top of the per-waveform VBlank repaints.

Measured on the test harness, three oscillators, process CPU (median):

| State | Before |
|---|---|
| Software, playing | 109 % |
| Software, stopped and silent | 60 % |
| GPU, stopped and silent | 86 % |
| GPU, playing | 68 % |
| No oscillators (harness baseline) | 40 % |

An idle GPU editor cost more than a playing one.

## Decision

One frame driver, and a frame is presented only when it differs from the last.

1. **`GpuRenderCoordinator::updateRendering()`, called from the editor's 60 Hz
   timer, is the only per-tick driver, in both render modes.** It calls
   `WaveformComponent::advanceFrame()` once per waveform. No component may own a
   `VBlankAttachment` or timer that repaints a waveform.
2. **`WaveformPresenter` counts distinct frames.** `process()` starts a new
   `getFrameRevision()` only when the display buffers, scale, gain, stereo
   layout, trigger state, correlation or processing mode differ from the
   previous frame. Silence, a stopped host and a steady triggered tone repeat
   the same frame and produce nothing new.
3. **`advanceFrame()` reports a change when the revision moved or a setting
   changed** (colour, line width, preset, size, visibility, grid, highlight,
   trigger, gain, mode). Setters request a frame only when the value really
   changes, because some run on every refresh pass. A hidden view skips the audio
   work but still reports the hide once, so the GL scene drops it.
4. **Software views repaint themselves when changed, and are opaque** when the
   pane background is, so JUCE skips painting the pane underneath.
5. **GPU views repaint their JUCE overlay only when it changed** (axis labels,
   trigger readout, correlation meter, "has data"). Changed frames are pushed to
   the GL renderer (`OpenGLLifecycleManager::pushWaveformData`) and drawn, then
   the GL scene keeps drawing a settle tail (`GpuRenderCoordinator::settleSecondsFor`):
   at least 0.5 s so film grain does not stop mid-step, and as long as the slowest
   trail on screen needs to fade below 1/255 (`TrailsEffect::secondsToFadeOut`), so a
   slow trail fades out instead of freezing part-way.
6. **Software frames are paced by what they cost to paint, across the process.** Software
   views paint on the message thread that every instance and the host's UI share, so one
   `FramePacer` per process (owned by `PluginFactory`, injected through
   `PluginProcessorConfig` and `ServiceContext`) gates every editor. Each
   `WaveformComponent::paint()` reports its time to it as it paints; the driver asks
   `tryStartFrame()` before advancing a software frame. A window of frames is held until
   the thread has been free as long as the window painted (`windowStart + 2 × paint`); the
   first editor to start after that opens the next window and every editor that ticks before
   those frames paint joins it, so all editors update together and none is starved. Frames
   cheaper than the timer interval are never held back. A forced frame waits for the pacer,
   it is not dropped. A pacer per editor was not enough: 16 software editors each kept to
   half the thread and together took all of it.
7. **`forceRepaint()` stays for scene changes no waveform reports itself**
   (theme, pane reorder, oscillator add/remove, editor resize). It now presents
   every waveform on the next tick in either mode.

## Rules

1. **Never re-enable `setContinuousRepainting(true)`** (`scripts/forbidden_patterns_lint.py`).
2. **Never `repaint()` a waveform per tick.** Anything a waveform draws that can
   change without a new frame belongs in the presenter's frame comparison, the
   view's overlay state, or a setter that requests a frame.
3. **A new waveform setting requests a frame only when its value changes.**
4. **Anything repainting on a timer inside a GPU editor costs a full GL frame per
   repaint.** Repaint the smallest component that changed, and only when it changed.
5. **Never bypass the software frame pacer** to make frames arrive sooner, and never give
   an editor a pacer of its own: the host's message thread must stay at least half free
   whatever the trace and editor count.

## Failure modes and their symptoms

| Symptom | Likely cause |
|---|---|
| A setting change shows only once audio moves | Its setter does not request a frame. |
| Trace freezes while audio plays | The presenter's frame comparison misses a field the trace depends on. |
| Idle editor still burns CPU | Something repaints per tick (a timer, a VBlank) inside the editor; in GPU mode every such repaint is a GL frame. Sample the process and look for `renderFrame` under `callVBlankListeners` or a timer callback. |
| Film grain freezes on a steady triggered tone | Expected: the frame repeats, so after the settle tail nothing is drawn. |
| Software mode with many traces updates a few times a second | Expected under load: the pacer keeps the message thread half free. Profile paint (`TraceBand`, CoreGraphics fill) to raise the rate. |
| Host or harness calls time out in software mode | Something paints outside `WaveformComponent::paint` (not paced), or a paint path bypasses `TraceBand`. Sample the main thread during the stall. |

## Verification

- `tests/test_waveform_frames.cpp`: repeated input is not a new frame; new
  audio, settings, size and visibility are; a hidden view does no audio work; a
  held display presents nothing new; a frame read by the harness is still
  presented; software views are opaque and GPU views are not.
- Harness CPU probe (three oscillators, software and GPU, playing and silent)
  before and after; recorded in the polish session log.
- `tests/test_frame_pacer.cpp`: cheap frames keep the timer's rate; after a slow window
  the thread stays free as long again; 4–16 editors together take 40–55 % of the thread
  and draw equally often; a waveform's paint reaches the process pacer.
- e2e `test_sixteen_instances.py`: 16 software editors stay responsive (per-track resets,
  save/load round trip).
- e2e `test_long_sequence_stability.py::test_latency_stable_across_many_adds`: adds at
  30–40 software traces within 30× of the first ten (67× before pacing).
