"""
E2E coverage for the edge trigger (timing section, waveform mode "Triggered").

What bugs these tests catch:
- Edge / level controls not shown for Triggered, or left visible in other modes.
- Edge or level changes not reaching the timing engine (cosmetic controls).
- Waveforms never aligning to a crossing even with a steady tone playing.
- Trigger edge / level / mode lost across state save/load.
- Dragging the level line on the scope does not set the level, or sets it
  without the sidebar field and the waveform following.
"""

from __future__ import annotations

import pytest
from multiscoper_test_utils import MultiScoperTestClient

DROPDOWN = "sidebar_timing_waveformModeDropdown"
EDGE_BAR = "sidebar_timing_triggerEdge"
EDGE_RISING = "sidebar_timing_triggerEdge_rising"
EDGE_FALLING = "sidebar_timing_triggerEdge_falling"
EDGE_BOTH = "sidebar_timing_triggerEdge_both"
LEVEL_FIELD = "sidebar_timing_triggerLevelField"

# WaveformTriggerMode values reported by /diagnostic/snapshot -> timing.triggerMode
TRIGGER_NONE = 0
TRIGGER_RISING = 1
TRIGGER_FALLING = 2
TRIGGER_BOTH = 6


def _timing(client: MultiScoperTestClient) -> dict:
    snapshot = client.get_diagnostic_snapshot() or {}
    return snapshot.get("timing", {})


def _select_mode(client: MultiScoperTestClient, mode: str) -> None:
    assert client.select_dropdown_item(DROPDOWN, mode), f"could not select {mode!r}"
    client.wait_until(
        lambda: client.get_element(DROPDOWN).extra.get("selectedId") == mode,
        timeout_s=3.0,
        desc=f"waveform mode {mode!r} selected",
    )


@pytest.fixture
def expanded_timing(editor: MultiScoperTestClient):
    editor.click("sidebar_timing")
    editor.wait_for_element(DROPDOWN, timeout_s=3.0)
    yield editor
    # Leave the shared harness in the default mode for later tests.
    editor.select_dropdown_item(DROPDOWN, "Free Running")


class TestTriggerControlsVisibility:
    def test_edge_and_level_appear_only_in_triggered_mode(self, expanded_timing: MultiScoperTestClient):
        c = expanded_timing
        _select_mode(c, "Free Running")
        assert not c.element_visible(EDGE_BAR)
        assert not c.element_visible(LEVEL_FIELD)

        _select_mode(c, "Triggered")
        c.wait_for_visible(EDGE_BAR, timeout_s=3.0)
        c.wait_for_visible(LEVEL_FIELD, timeout_s=3.0)
        assert c.element_visible(EDGE_BAR)
        assert c.element_visible(LEVEL_FIELD)

        _select_mode(c, "Restart on Note")
        assert c.wait_for_not_visible(EDGE_BAR, timeout_s=3.0)
        assert c.wait_for_not_visible(LEVEL_FIELD, timeout_s=3.0)


class TestTriggerEngineWiring:
    def test_edge_buttons_select_engine_trigger_mode(self, expanded_timing: MultiScoperTestClient):
        c = expanded_timing
        _select_mode(c, "Triggered")
        c.wait_for_visible(EDGE_BAR, timeout_s=3.0)

        for button, expected in (
            (EDGE_FALLING, TRIGGER_FALLING),
            (EDGE_BOTH, TRIGGER_BOTH),
            (EDGE_RISING, TRIGGER_RISING),
        ):
            assert c.click(button), f"{button} not clickable"
            c.wait_until(
                lambda e=expected: _timing(c).get("triggerMode") == e,
                timeout_s=3.0,
                desc=f"engine trigger mode {expected}",
            )
            assert _timing(c).get("triggerMode") == expected

        _select_mode(c, "Free Running")
        c.wait_until(lambda: _timing(c).get("triggerMode") == TRIGGER_NONE, timeout_s=3.0, desc="trigger disarmed")
        assert _timing(c).get("triggerMode") == TRIGGER_NONE

    def test_level_field_sets_signed_trigger_level(self, expanded_timing: MultiScoperTestClient):
        c = expanded_timing
        _select_mode(c, "Triggered")
        c.wait_for_visible(LEVEL_FIELD, timeout_s=3.0)

        assert c.set_slider(LEVEL_FIELD, -0.25)
        c.wait_until(
            lambda: abs(_timing(c).get("triggerThreshold", 99.0) + 0.25) < 1e-3,
            timeout_s=3.0,
            desc="engine trigger level -0.25",
        )
        assert abs(_timing(c)["triggerThreshold"] + 0.25) < 1e-3


class TestTriggerLocksWaveform:
    def test_steady_tone_frames_are_triggered(self, playing_oscillator, expanded_timing: MultiScoperTestClient):
        c = expanded_timing
        _select_mode(c, "Triggered")

        c.wait_until(
            lambda: c.get_displayed_waveform().get("frameTriggered") is True,
            timeout_s=5.0,
            desc="waveform frame aligned to a rising crossing",
        )
        waveform = c.get_displayed_waveform()
        assert waveform.get("triggerEnabled") is True
        assert waveform.get("triggerEdge") == "Rising"

        _select_mode(c, "Free Running")
        c.wait_until(
            lambda: c.get_displayed_waveform().get("frameTriggered") is False,
            timeout_s=5.0,
            desc="waveform back to free-running",
        )
        assert c.get_displayed_waveform().get("triggerEnabled") is False

    def test_level_above_signal_falls_back_to_free_running(
        self, playing_oscillator, expanded_timing: MultiScoperTestClient
    ):
        """Bug caught: an unreachable level freezes or blanks the display instead of Auto fallback."""
        c = expanded_timing
        _select_mode(c, "Triggered")
        c.wait_for_visible(LEVEL_FIELD, timeout_s=3.0)
        assert c.set_slider(LEVEL_FIELD, 0.95)  # The test tone peaks at 0.8

        c.wait_until(
            lambda: c.get_displayed_waveform().get("triggerLevel", 0.0) > 0.9,
            timeout_s=3.0,
            desc="waveform received the new level",
        )
        c.wait_until(
            lambda: c.get_displayed_waveform().get("frameTriggered") is False,
            timeout_s=5.0,
            desc="untriggerable level falls back to free-running",
        )
        assert c.get_displayed_waveform().get("hasWaveformData") is True


class TestTriggerPersistence:
    def test_triggered_mode_edge_and_level_survive_save_load(self, expanded_timing: MultiScoperTestClient, tmp_path):
        c = expanded_timing
        _select_mode(c, "Triggered")
        c.wait_for_visible(EDGE_BAR, timeout_s=3.0)
        assert c.click(EDGE_FALLING)
        assert c.set_slider(LEVEL_FIELD, -0.25)
        c.wait_until(
            lambda: (
                _timing(c).get("triggerMode") == TRIGGER_FALLING
                and abs(_timing(c).get("triggerThreshold", 99.0) + 0.25) < 1e-3
            ),
            timeout_s=3.0,
            desc="falling edge at -0.25 applied",
        )

        path = str(tmp_path / "trigger_state.xml")
        assert c.save_state(path)
        c.reset_state()
        c.wait_until(
            lambda: _timing(c).get("triggerMode") == TRIGGER_NONE, timeout_s=3.0, desc="state reset clears trigger"
        )

        assert c.load_state(path)
        c.click("sidebar_timing")
        c.wait_for_element(DROPDOWN, timeout_s=3.0)
        c.wait_until(
            lambda: c.get_element(DROPDOWN).extra.get("selectedId") == "Triggered",
            timeout_s=3.0,
            desc="Triggered restored in the dropdown",
        )
        timing = _timing(c)
        assert timing.get("triggerMode") == TRIGGER_FALLING
        assert abs(timing.get("triggerThreshold", 99.0) + 0.25) < 1e-3


class TestTriggerLevelDrag:
    def test_dragging_the_level_line_sets_the_level_everywhere(
        self, editor: MultiScoperTestClient, source_id: str, expanded_timing: MultiScoperTestClient
    ):
        """Bug caught: the level line on the scope was only a picture; the level could be set
        only by typing in the sidebar field."""
        c = expanded_timing
        assert c.add_oscillator(source_id, name="Drag", mode="Mono") is not None
        c.wait_for_oscillator_count(1, timeout_s=3.0)
        c.transport_play()
        try:
            c.wait_until(c.is_playing, timeout_s=2.0, desc="transport to start")
            c.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=0.8)
            c.wait_for_waveform_data(pane_index=0, timeout_s=5.0)
            _select_mode(c, "Triggered")
            c.wait_for_visible(LEVEL_FIELD, timeout_s=3.0)
            assert c.set_slider(LEVEL_FIELD, 0.0)
            c.wait_until(lambda: abs(_timing(c).get("triggerThreshold", 99.0)) < 1e-3, timeout_s=3.0, desc="level 0")

            # A drag starts at the body's centre: one mono lane draws level 0 there
            assert c.drag_offset("pane_body", 0, -40)

            c.wait_until(lambda: _timing(c).get("triggerThreshold", 0.0) > 0.05, timeout_s=3.0, desc="level raised")
            level = _timing(c)["triggerThreshold"]
            c.wait_until(
                lambda: abs(c.get_displayed_waveform().get("triggerLevel", 99.0) - level) < 1e-3,
                timeout_s=3.0,
                desc="waveform draws the dragged level",
            )
            field = c.get_element(LEVEL_FIELD)
            assert field is not None
            assert abs(float(field.extra.get("value", 99.0)) - level) < 0.01, (
                f"the sidebar field must show the dragged level {level}, shows {field.extra.get('value')}"
            )
        finally:
            c.transport_stop()
