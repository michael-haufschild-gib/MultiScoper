"""
E2E tests for the status bar component.

What bugs these tests catch:
- Status bar labels not registered or not visible
- FPS counter showing 0 when rendering is active
- Oscillator count label not updating after add/remove
- Source count label not reflecting available sources
- Rendering mode label not updating after GPU toggle
- Memory usage not reported
"""

import pytest
from multiscoper_test_utils import MultiScoperTestClient

STATUS_BAR_LABELS = (
    ("statusBar_fps", "FPS"),
    ("statusBar_cpu", "CPU"),
    ("statusBar_mem", "Memory"),
    ("statusBar_osc", "Oscillator count"),
    ("statusBar_src", "Source count"),
    ("statusBar_mode", "Render mode"),
)


class TestStatusBarVisibility:
    """Verify status bar labels are registered and visible."""

    @pytest.mark.parametrize(("label_id", "description"), STATUS_BAR_LABELS)
    def test_label_exists(self, editor: MultiScoperTestClient, label_id: str, description: str):
        """
        Bug caught: status bar label not registered in element registry,
        making it impossible for tests to verify metrics display.
        """
        if not editor.element_exists(label_id):
            pytest.fail(f"{description} label not registered")

        el = editor.get_element(label_id)
        assert el is not None
        assert el.visible, f"{description} label should be visible"


class TestStatusBarContent:
    """Verify status bar labels show meaningful content."""

    def test_oscillator_count_updates(self, editor: MultiScoperTestClient, source_id: str):
        """
        Bug caught: oscillator count label not updating after add operation.
        """
        osc_label = "statusBar_osc"
        if not editor.element_exists(osc_label):
            pytest.fail("Oscillator count label not registered")

        # Add oscillator
        osc_id = editor.add_oscillator(source_id, name="StatusBar Test")
        assert osc_id is not None
        editor.wait_for_oscillator_count(1, timeout_s=3.0)

        # Status bar is updated by a timer-based metrics controller; poll
        # until the label reflects the new oscillator count.
        editor.wait_until(
            lambda: (el := editor.get_element(osc_label)) and el.extra.get("text") and "1" in el.extra["text"],
            timeout_s=3.0,
            desc="oscillator count label to update",
        )

    def test_source_count_positive(self, editor: MultiScoperTestClient):
        """
        Bug caught: source count label showing 0 when sources exist.
        """
        src_label = "statusBar_src"
        if not editor.element_exists(src_label):
            pytest.fail("Source count label not registered")

        sources = editor.get_sources()
        if not sources:
            pytest.fail("No sources available")

        el = editor.get_element(src_label)
        if el and el.extra.get("text"):
            text = el.extra["text"]
            # Should not show "0" when sources exist
            assert "0" not in text or len(sources) == 0, (
                f"Source count label shows '{text}' but {len(sources)} sources exist"
            )


class TestStatusBarDuringPlayback:
    """Verify status bar labels update meaningfully during audio activity."""

    def test_fps_positive_during_playback(self, editor: MultiScoperTestClient, source_id: str):
        """
        Bug caught: FPS counter stuck at 0 when rendering is active because
        the metrics controller timer is not started.
        """
        fps_label = "statusBar_fps"
        if not editor.element_exists(fps_label):
            pytest.fail("FPS label not registered")

        osc_id = editor.add_oscillator(source_id, name="FPS Test")
        assert osc_id is not None

        editor.transport_play()
        editor.wait_until(editor.is_playing, timeout_s=2.0, desc="transport playing")
        editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=0.8)

        # FPS label should eventually show a positive value
        try:
            editor.wait_until(
                lambda: (
                    (el := editor.get_element(fps_label))
                    and el.extra.get("text")
                    and any(c.isdigit() and c != "0" for c in el.extra["text"])
                ),
                timeout_s=5.0,
                desc="FPS label to show positive value",
            )
        except TimeoutError:
            el = editor.get_element(fps_label)
            text = el.extra.get("text", "") if el else ""
            pytest.fail(f"FPS label did not show positive value, got '{text}'")
        finally:
            editor.transport_stop()

    def test_fps_reads_idle_when_nothing_moves_and_counts_frames_when_it_does(
        self, editor: MultiScoperTestClient, source_id: str
    ):
        """
        Bug caught: the readout counted the editor's ticks, so it showed about 60 FPS while
        nothing was drawn (frames are drawn only when the picture changes) and "0.0 FPS" in the
        error colour before its first reading.
        """
        fps_label = "statusBar_fps"

        def text() -> str:
            el = editor.get_element(fps_label)
            return el.extra.get("text", "") if el else ""

        assert editor.add_oscillator(source_id, name="Idle Test")
        editor.wait_for_oscillator_count(1, timeout_s=3.0)
        assert editor.set_track_audio(0, waveform="silence")
        editor.transport_stop()
        editor.wait_until(
            lambda: text() == "Idle", timeout_s=6.0, desc=f"an idle display reading Idle (got '{text()}')"
        )

        editor.transport_play()
        try:
            assert editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=0.8)
            editor.wait_until(
                lambda: text().endswith(" FPS") and int(text().split()[0]) >= 20,
                timeout_s=6.0,
                desc=f"a moving trace counted in frames (got '{text()}')",
            )
        finally:
            editor.transport_stop()

    def test_oscillator_count_after_delete(self, editor: MultiScoperTestClient, source_id: str):
        """
        Bug caught: oscillator count label not decrementing after deletion.
        """
        osc_label = "statusBar_osc"
        if not editor.element_exists(osc_label):
            pytest.fail("Oscillator count label not registered")

        id1 = editor.add_oscillator(source_id, name="Count Del 1")
        assert editor.add_oscillator(source_id, name="Count Del 2")
        editor.wait_for_oscillator_count(2, timeout_s=3.0)

        editor.wait_until(
            lambda: (el := editor.get_element(osc_label)) and el.extra.get("text") and "2" in el.extra["text"],
            timeout_s=3.0,
            desc="osc count to show 2",
        )

        # Delete one
        editor.delete_oscillator(id1)
        editor.wait_for_oscillator_count(1, timeout_s=3.0)

        # Wait for label to update
        try:
            editor.wait_until(
                lambda: (el := editor.get_element(osc_label)) and el.extra.get("text") and "1" in el.extra["text"],
                timeout_s=3.0,
                desc="osc count to update after delete",
            )
        except TimeoutError:
            el = editor.get_element(osc_label)
            text = el.extra.get("text", "") if el else ""
            pytest.fail(f"Osc count label did not update after delete, got '{text}'")

    def test_render_mode_label_updates_after_gpu_toggle(self, editor: MultiScoperTestClient):
        """
        Bug caught: render mode label showing stale value after GPU toggle.
        """
        mode_label = "statusBar_mode"
        if not editor.element_exists(mode_label):
            pytest.fail("Render mode label not registered")

        # Expand options and toggle GPU
        if not editor.element_exists("sidebar_options"):
            pytest.fail("Options section not registered")
        editor.click("sidebar_options")

        toggle_id = "sidebar_options_gpuRenderingToggle"
        if not editor.element_exists(toggle_id):
            pytest.fail("GPU toggle not registered")

        def label_text():
            el = editor.get_element(mode_label)
            return el.extra.get("text", "") if el else ""

        text_before = label_text()
        assert text_before in ("OpenGL", "Software"), f"unexpected render mode label '{text_before}'"
        toggled = "Software" if text_before == "OpenGL" else "OpenGL"

        assert editor.click(toggle_id)
        editor.wait_until(lambda: label_text() == toggled, timeout_s=3.0, desc=f"render mode label to read {toggled}")

        assert editor.click(toggle_id)
        editor.wait_until(
            lambda: label_text() == text_before, timeout_s=3.0, desc=f"render mode label back to {text_before}"
        )

    def test_all_labels_have_text_during_activity(self, editor: MultiScoperTestClient, source_id: str):
        """
        Bug caught: status bar labels showing empty strings during active
        rendering, indicating the metrics controller is not feeding data.
        """
        osc_id = editor.add_oscillator(source_id, name="Labels Test")
        assert osc_id is not None

        editor.transport_play()
        editor.wait_until(editor.is_playing, timeout_s=2.0, desc="transport playing")
        editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=0.8)

        def empty_labels():
            return [
                label_id
                for label_id, _ in STATUS_BAR_LABELS
                if not ((el := editor.get_element(label_id)) and el.extra.get("text"))
            ]

        # Metrics refresh on a timer; every label must have text within a few ticks.
        editor.wait_until(lambda: not empty_labels(), timeout_s=5.0, desc="every status bar label to have text")
        editor.transport_stop()

    def test_labels_survive_editor_lifecycle(self, client: MultiScoperTestClient):
        """
        Bug caught: status bar labels not re-registered after editor
        close/reopen, making them invisible to test automation.
        """
        client.reset_state()
        client.wait_until(
            lambda: len(client.get_oscillators()) == 0,
            timeout_s=3.0,
            desc="state reset",
        )
        client.open_editor()

        labels = ["statusBar_fps", "statusBar_osc", "statusBar_src"]
        found_before = sum(1 for label in labels if client.element_exists(label))

        client.close_editor()
        client.open_editor()

        found_after = sum(1 for label in labels if client.element_exists(label))
        client.close_editor()

        assert found_after >= found_before, (
            f"Labels should re-register after reopen: before={found_before}, after={found_after}"
        )
