# ADR-020: Frozen History View (Hold and Scroll Back)

## Status

Accepted (2026-11-28). Implements the freeze and scrubbing parts of
[PRD 003](../prd/003_timeline_navigation.md).

## Context

Each source's capture buffer keeps 1, 4, 10 or 30 s of audio (Options → Buffer),
but every display read returns the newest samples only (`IAudioBuffer::readBlocking`),
and a display window is at most 4 s. Hold stopped processing and kept one frame.
Nothing could show audio older than the current window, so a transient the user
noticed a moment late was gone.

## Decision

1. **A held pane shows a still copy of its sources' history.**
   `FrozenCaptureBuffer` (core) is an `IAudioBuffer` holding a copy of everything
   a live buffer held at the moment of freezing. Its reads return the newest samples
   that end `viewOffset` samples before that moment; metadata timestamps move back by
   the same amount. `WaveformPresenter::setFrozenSource` reads it in place of the
   live buffer, so processing modes, trigger, decimation, auto-scale and both render
   paths work on history with no special cases.
2. **The pane owns one copy per source and one offset.** `WaveformStack::setHoldDisplay`
   copies each distinct source once, so traces of one source stay in step, and
   `setHistoryOffsetSeconds` converts seconds to samples per copy (sources can have
   different capture rates). The offset is clamped so a whole display window stays
   inside the shortest copy; a longer window re-clamps it.
3. **Hold stays the one freeze control.** `PaneComponent` owns the held state and the
   hold button. `PaneBody` asks it to hold (`onHoldChangeRequested(true)`) when the
   user scrolls back while live, and to release when they press Live, so the button
   and the pane never disagree.
4. **Input**: sideways wheel, or Shift + vertical wheel, over the trace area moves the
   view (positive deltas go back in time, as a `juce::Viewport` scrolls left). Plain
   vertical wheel still reaches the editor's viewport. The `HistoryTimeline` scrubber
   under a held pane takes click and drag (a grab inside the view span drags it without
   jumping), arrow keys (a quarter window), Home and End, and exposes itself to screen
   readers as a slider over seconds before the moment of freezing.
5. **A held view outlives what shows it.** `WaveformStack::HeldHistory` is the pane's
   copies (keyed by the source buffer's owner through `std::owner_less`, so a new
   buffer at a freed one's address never inherits its copy) plus the offset.
   `OscillatorPanelController` takes it from every held pane before a rebuild and hands
   it to the pane with the same id afterwards (`PaneComponent::holdWith`), after the
   window length is re-applied so the offset clamps against the real window. Within a
   held pane, a trace that is added or switched to another source is frozen when that
   happens, at the pane's offset; the copy of a source no trace shows is dropped.
6. **Freezing renders the copy at once** (`WaveformComponent::setFrozenHistory` requests
   a frame). A held view re-renders the copy whenever a frame is requested (scroll,
   setting change), so held audio follows gain, mode and colour changes.

## Consequences

- Memory: a freeze copies the whole history of each source in the pane, about
  1.5 MB on the default 4 s buffer at 48 kHz and 11.5 MB on 30 s; it is freed on
  release.
- A rebuild (GPU toggle, oscillator add or remove anywhere) keeps every held pane on
  the moment it froze, at the same offset. A source first shown in a held pane is frozen
  later than the rest, so its copy ends at a later moment.
- Not covered yet: timeline zoom, amplitude minimap, freeze at the DAW playhead, export
  of the visible range.

## Verification

- `tests/test_history_scrollback.cpp`: frozen reads, offsets and clamping; the pane
  flow (hold, wheel, Shift + wheel, scrubber click/drag/keys, Live, window changes); a
  held view handed to a rebuilt pane; traces added or switched to another source while held.
- `tests/test_oscillator_panel_controller.cpp`: a refresh keeps a held pane on the same copy
  with its hold button lit, and leaves a live pane live.
- `tests/e2e/test_history_scrollback.py`: scrolling back in the harness freezes the
  pane, lights the hold button and finds a tone that already passed; Live returns to
  live audio; switching to the GPU renderer (which rebuilds every pane) keeps the held view.
  The harness reports `history` per waveform in the GUI snapshot.
