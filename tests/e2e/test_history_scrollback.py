"""
E2E: hold and scroll back through captured history (PRD 003 timeline navigation).

What bugs these tests catch:
- The capture buffer keeps seconds of history, but the display could only show the
  newest window: a transient noticed a moment late was gone, even with Hold.
- Scrolling back while live must freeze the pane and light its hold button; a button
  that disagrees with the pane leaves the user unsure whether they see live audio.
- Live must release the hold and snap the display back to the live input.
- Switching the renderer rebuilds every pane; a rebuild used to drop the frozen copy
  and put a held pane back on live audio.

All assertions are programmatic (hold toggle, waveform state, displayed peaks).
"""

from __future__ import annotations

from multiscoper_test_utils import MultiScoperTestClient
from page_objects import PaneActionBarPage

PANE_BODY = "pane_body"
GPU_TOGGLE = "sidebar_options_gpuRenderingToggle"
TIMELINE = "pane_historyTimeline"
LIVE_BTN = "pane_liveBtn"
LOUD, QUIET, LATER = 0.8, 0.2, 0.5


def _history(editor: MultiScoperTestClient) -> dict | None:
    """Where the first trace's held view sits in its history; None while live."""
    waveform = editor.get_displayed_waveform(0, 0)
    return waveform.get("history") if waveform else None


def _play_for(editor: MultiScoperTestClient, seconds: float) -> None:
    """Wait until the transport has played this much more audio."""
    start = editor.get_transport_state()["positionSeconds"]
    editor.wait_until(
        lambda: editor.get_transport_state()["positionSeconds"] - start >= seconds,
        timeout_s=seconds + 3.0,
        desc=f"{seconds} s of audio played",
    )


def _shows(editor: MultiScoperTestClient, level: float) -> bool:
    return abs(editor.get_displayed_peaks()["primary"] - level) < 0.06


def _gpu_ready(editor: MultiScoperTestClient) -> bool:
    snapshot = editor.get_diagnostic_snapshot() or {}
    return bool(snapshot.get("gui", {}).get("gpu", {}).get("engineReady"))


class TestHistoryScrollback:
    def test_scrolling_back_freezes_the_pane_and_shows_audio_that_has_passed(
        self, editor: MultiScoperTestClient, oscillator: str, pane_action_bar: PaneActionBarPage
    ):
        editor.transport_play()
        editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=LOUD)
        editor.wait_until(lambda: _shows(editor, LOUD), timeout_s=5.0, desc="loud tone on screen")
        _play_for(editor, 1.0)  # a second of loud history
        editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=QUIET)
        editor.wait_until(lambda: _shows(editor, QUIET), timeout_s=5.0, desc="quiet tone on screen")
        _play_for(editor, 0.5)
        assert not editor.element_visible(TIMELINE), "no scrubber while live"

        # One sideways scroll back: the pane freezes and its hold button lights up.
        assert editor.scroll(PANE_BODY, delta_y=0.0, delta_x=0.25) is not None
        editor.wait_until(
            lambda: pane_action_bar.is_hold_toggled() is True, timeout_s=2.0, desc="scrolling back engaged hold"
        )
        history = editor.wait_until(lambda: _history(editor), timeout_s=2.0, desc="held view reports its history")
        assert history["lengthSeconds"] >= 3.0, f"the default 4 s buffer is frozen whole: {history}"
        assert history["offsetSeconds"] > 0.0, f"the view moved back: {history}"
        assert editor.element_visible(TIMELINE), "the scrubber shows while held"

        # Keep scrolling back until the loud tone that already passed is on screen again.
        def loud_found() -> bool:
            if _shows(editor, LOUD):
                return True
            editor.scroll(PANE_BODY, delta_y=0.0, delta_x=0.1)
            return False

        editor.wait_until(loud_found, timeout_s=8.0, poll_s=0.2, desc="loud tone found by scrolling back")
        offset = _history(editor)["offsetSeconds"]
        assert 0.4 < offset < history["lengthSeconds"], f"the loud tone lies a moment back, found at {offset:.2f} s"

        # Live: the hold is released and the display follows the input again.
        assert editor.click(LIVE_BTN), "Live must be clickable while held"
        editor.wait_until(lambda: pane_action_bar.is_hold_toggled() is False, timeout_s=2.0, desc="Live released hold")
        editor.wait_until(lambda: _history(editor) is None, timeout_s=2.0, desc="view back on live audio")
        editor.wait_until(lambda: _shows(editor, QUIET), timeout_s=5.0, desc="live quiet tone on screen")
        assert not editor.element_visible(TIMELINE), "the scrubber hides when live"
        editor.transport_stop()

    def test_releasing_hold_from_its_button_also_leaves_history(
        self, editor: MultiScoperTestClient, oscillator: str, pane_action_bar: PaneActionBarPage
    ):
        editor.transport_play()
        editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=QUIET)
        editor.wait_until(lambda: _shows(editor, QUIET), timeout_s=5.0, desc="tone on screen")

        pane_action_bar.toggle_hold()
        editor.wait_until(lambda: _history(editor), timeout_s=2.0, desc="hold froze the history")
        assert editor.element_visible(TIMELINE)

        pane_action_bar.toggle_hold()
        editor.wait_until(lambda: _history(editor) is None, timeout_s=2.0, desc="released view is live")
        assert not editor.element_visible(TIMELINE)
        editor.transport_stop()

    def test_a_held_view_survives_switching_the_renderer(
        self,
        editor: MultiScoperTestClient,
        oscillator: str,
        pane_action_bar: PaneActionBarPage,
        options_section: MultiScoperTestClient,
    ):
        editor.transport_play()
        editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=QUIET)
        editor.wait_until(lambda: _shows(editor, QUIET), timeout_s=5.0, desc="tone on screen")
        _play_for(editor, 1.0)

        pane_action_bar.toggle_hold()
        editor.wait_until(lambda: _history(editor), timeout_s=2.0, desc="hold froze the history")
        editor.scroll(PANE_BODY, delta_y=0.0, delta_x=0.25)
        held = editor.wait_until(
            lambda: (h := _history(editor)) and h["offsetSeconds"] > 0.0 and h, timeout_s=2.0, desc="view moved back"
        )
        editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=LATER)  # live input moves on
        _play_for(editor, 0.5)

        try:
            assert editor.toggle(GPU_TOGGLE, True)
            editor.wait_until(lambda: _gpu_ready(editor), timeout_s=5.0, desc="panes rebuilt for the GL renderer")

            assert pane_action_bar.is_hold_toggled() is True, "the rebuilt pane is still held"
            after = _history(editor)
            assert after is not None, "the rebuilt pane still shows history, not live audio"
            assert after["offsetSeconds"] == held["offsetSeconds"], f"same point in time: {held} -> {after}"
            assert after["lengthSeconds"] == held["lengthSeconds"], f"the same frozen copy: {held} -> {after}"
            assert editor.element_visible(TIMELINE)
            editor.wait_until(lambda: _shows(editor, QUIET), timeout_s=2.0, desc="the held tone, not the live one")
        finally:
            editor.toggle(GPU_TOGGLE, False)
            editor.transport_stop()
