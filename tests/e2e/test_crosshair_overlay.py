"""
E2E coverage for the CrosshairOverlay component that tracks the mouse
within the pane and displays time / amplitude values at the cursor.

What bugs these tests catch:
- Crosshair overlay starts visible when it should be hidden until the
  mouse enters the pane (flashes on load).
- Hover on the pane does not make the overlay visible → user gets no
  cursor-tracked readout.
- The readout disagrees with the trace: wrong lane, wrong scale, or display
  gain reported as signal level.
- The tooltip does not say which source and mode it reads, or reports the
  pointer height instead of each channel's sample at the pointer's time.
- Crosshair stays visible after mouse leaves the pane (stale overlay
  covering waveform).
- Overlay has a registered testId but fires zero paint events (user
  sees nothing even though the state says "visible").
"""

from __future__ import annotations

from multiscoper_test_utils import MultiScoperTestClient

OVERLAY = "crosshairOverlay"
PANE_BODY = "pane_body"
GAIN = "sidebar_options_gainSlider"
PADDING = 4  # PaneBody insets the trace area, and the crosshair with it


class TestCrosshairOverlayRegistration:
    def test_overlay_registered(self, editor: MultiScoperTestClient, oscillator: str):
        """Bug caught: overlay constructed without testId → invisible
        to e2e tests."""
        assert editor.element_exists(OVERLAY), "crosshair overlay must be registered with the harness"

    def test_overlay_shows_only_while_the_pointer_is_over_it(self, editor: MultiScoperTestClient, oscillator: str):
        """Bug caught: overlay starts visible (crosshair lines + tooltip
        shown over waveform even before the user enters the pane).

        The harness window can open under a pointer resting on the screen, and then the
        crosshair rightly shows, so the check is the contract itself: the overlay shows
        exactly when the pointer is over the trace area."""
        el = editor.get_element(OVERLAY)
        body = editor.get_element(PANE_BODY)
        assert el is not None
        assert body is not None
        pointer_over = body.extra.get("pointerOver")
        assert pointer_over is not None, "the harness must say where the pointer is"
        assert el.visible == pointer_over, f"crosshair visible={el.visible} but pointer over the pane={pointer_over}"


class TestCrosshairReadout:
    """Hovering the trace reports the signal at the pointer, as the trace draws it."""

    @staticmethod
    def _readout(editor: MultiScoperTestClient, across: float, down: float, mode: str, accept=None) -> dict:
        """Hover the trace area at fractions of its size until the readout is of a trace
        in mode and passes accept (mode, gain and audio reach the pane asynchronously),
        and return the readout."""
        body = editor.wait_for_element(PANE_BODY, timeout_s=3.0)
        width, height = body.width - 2 * PADDING, body.height - 2 * PADDING
        offset = (PADDING + round(across * width), PADDING + round(down * height))

        seen: list[dict | None] = [None]

        def attempt() -> dict | None:
            assert editor.hover(PANE_BODY, duration_ms=5000, offset=offset)
            el = editor.get_element(OVERLAY)
            seen[0] = readout = el.extra.get("readout") if el else None
            if not readout or readout["mode"] != mode:
                return None
            return readout if accept is None or accept(readout) else None

        try:
            return editor.wait_until(attempt, timeout_s=3.0, desc=f"crosshair readout of a {mode} trace")
        except TimeoutError as timeout:
            raise AssertionError(f"{timeout}; last readout: {seen[0]}") from timeout

    def test_hover_reports_the_value_and_time_under_the_pointer(self, editor: MultiScoperTestClient, oscillator: str):
        """Bug caught: the readout mapped the pointer height onto an invented
        +6..-60 dB scale over the whole pane, so a full-scale trace read +6 dB."""
        assert editor.update_oscillator(oscillator, mode="Mono")

        readout = self._readout(editor, 0.5, 0.25, "Mono")
        cursor = readout["cursor"]
        assert cursor["lane"] == "", f"one lane has no lane name, got {readout}"
        assert abs(cursor["value"] - 0.5) < 0.02, f"a quarter down a single lane is half scale, got {readout}"
        assert readout["timeMs"] > 0.0

        el = editor.get_element(OVERLAY)
        assert el.visible, "hovering the pane shows the crosshair"
        assert el.extra["crosshairVisible"] is True

        later = self._readout(editor, 0.75, 0.75, "Mono")
        assert abs(later["cursor"]["value"] + 0.5) < 0.02
        assert abs(later["timeMs"] - 1.5 * readout["timeMs"]) < 0.02 * later["timeMs"], "time grows across the window"

    def test_stereo_reads_the_lane_under_the_pointer(self, editor: MultiScoperTestClient, oscillator: str):
        assert editor.update_oscillator(oscillator, mode="FullStereo")

        top = self._readout(editor, 0.2, 0.125, "Stereo")
        assert top["cursor"]["lane"] == "L", top
        assert abs(top["cursor"]["value"] - 0.5) < 0.02, top
        bottom = self._readout(editor, 0.2, 0.75, "Stereo")
        assert bottom["cursor"]["lane"] == "R", bottom
        assert abs(bottom["cursor"]["value"]) < 0.02, f"the middle of the lower lane is its zero line, got {bottom}"

    def test_display_gain_zooms_but_the_reading_stays_in_signal_units(
        self, options_section: MultiScoperTestClient, oscillator: str
    ):
        editor = options_section
        assert editor.update_oscillator(oscillator, mode="Mono")
        assert editor.set_slider(GAIN, 6.0206)
        editor.wait_until(
            lambda: (wf := editor.get_displayed_waveform()) is not None and abs(wf["gainLinear"] - 2.0) < 0.01,
            timeout_s=3.0,
            desc="+6 dB display gain applied",
        )

        readout = self._readout(editor, 0.5, 0.25, "Mono")
        assert abs(readout["cursor"]["value"] - 0.25) < 0.02, f"at 2x zoom that height is a 0.25 signal, got {readout}"

    def test_tooltip_names_the_source_and_reads_each_channel_at_the_pointers_time(
        self, editor: MultiScoperTestClient, oscillator: str
    ):
        """Bug caught: the tooltip showed only the pointer height, so it could not
        say which source it read or what the trace held there. An antiphase 0.6 DC
        level is +0.6 on L and -0.6 on R at every sample the trace draws (a tone's
        edges ring through the capture's anti-alias filter, so its drawn peaks
        overshoot the generator amplitude)."""
        assert editor.update_oscillator(oscillator, mode="FullStereo")
        assert editor.set_track_audio(0, waveform="dc", amplitude=0.6, stereo="antiphase")
        assert editor.transport_play()

        def antiphase_dc(readout: dict) -> bool:
            values = {ch["name"]: ch["value"] for ch in readout["channels"]}
            return set(values) == {"L", "R"} and abs(values["L"] - 0.6) < 0.005 and abs(values["R"] + 0.6) < 0.005

        readout = self._readout(editor, 0.3, 0.6, "Stereo", accept=antiphase_dc)
        assert readout["cursor"]["lane"] == "R", "the pointer is in the lower lane"
        assert readout["source"] == "Test Oscillator", readout
        osc = editor.get_oscillator_by_id(oscillator)
        assert readout["colour"] == osc["colour"], f"the swatch is the trace's colour: {readout} vs {osc}"

    def test_pointer_leaving_hides_the_crosshair(self, editor: MultiScoperTestClient, oscillator: str):
        """Bug caught: crosshair stays on screen after the pointer leaves the pane."""
        assert editor.hover(PANE_BODY, duration_ms=200, offset=(40, 40))
        assert editor.get_element(OVERLAY).visible
        editor.wait_for_not_visible(OVERLAY, timeout_s=3.0)


class TestCrosshairOverlayStatePersistence:
    """The crosshair's visible state is transient — not persisted."""

    def test_crosshair_state_not_in_save_file(self, editor: MultiScoperTestClient, oscillator: str, tmp_path):
        """Bug caught: crosshair visibility accidentally serialized,
        causing loaded state to pop up a stale crosshair."""
        path = str(tmp_path / "cs_state.xml")
        assert editor.save_state(path)

        # Read raw XML and verify no leaking of the overlay state.
        with open(path, encoding="utf-8") as f:
            xml = f.read()
        # We can't assert any specific string, but the overlay's test
        # ID should never appear in state (state doesn't record UI
        # elements, only logical state).
        assert OVERLAY not in xml.lower(), f"{OVERLAY!r} must not appear in state XML"
