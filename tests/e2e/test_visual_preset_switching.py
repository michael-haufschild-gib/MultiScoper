"""
E2E coverage for the visual preset dropdown in add and config dialogs.

The visual preset dropdown lists "Default", "Vector Scope" and the trace
styles (Neon Glow, Dual Outline, Gradient Fill).  A preset picks the
shader the trace draws with and its effect stack, in both render modes.

What bugs these tests catch:
- Visual preset dropdown wired but selecting a preset doesn't apply
  any of its bundled overrides (the user picks "Vector Scope" and
  their waveform looks identical).
- Visual preset selection clobbers user-chosen colour without warning.
- Preset selection on one oscillator accidentally applies to all.
- Preset selection not persisted.
"""

from __future__ import annotations

from pathlib import Path

import pytest
from multiscoper_test_utils import MultiScoperTestClient
from page_objects import StateManager

CONFIG_DROPDOWN = "configPopup_visualPresetDropdown"
ADD_DROPDOWN = "addOscillatorDialog_visualPresetDropdown"
GPU_TOGGLE = "sidebar_options_gpuRenderingToggle"
AUTO_SCALE_TOGGLE = "sidebar_options_autoScaleToggle"
TRACE_STYLES = {"neon_glow": "Neon Glow", "dual_outline": "Dual Outline", "gradient_fill": "Gradient Fill"}


def _choose_preset(c: MultiScoperTestClient, preset_id: str) -> None:
    """Pick a visual preset for the first oscillator in its config popup, as a user does."""
    c.click("sidebar_oscillators_item_0_settings")
    c.wait_for_visible("configPopup", timeout_s=3.0)
    try:
        assert c.select_dropdown_item(CONFIG_DROPDOWN, preset_id)
        c.wait_until(
            lambda: c.get_element(CONFIG_DROPDOWN).extra.get("selectedId") == preset_id,
            timeout_s=3.0,
            desc=f"visual preset {preset_id} selected",
        )
    finally:
        c.click("configPopup_closeBtn")
        c.wait_for_not_visible("configPopup", timeout_s=3.0)


def _luma(rgb: dict) -> float:
    return 0.2126 * rgb["r"] + 0.7152 * rgb["g"] + 0.0722 * rgb["b"]


class TestVisualPresetInConfigPopup:
    def test_dropdown_populated(self, editor: MultiScoperTestClient, oscillator: str):
        """Bug caught: preset dropdown empty because factory registry
        not wired in constructor."""
        editor.click("sidebar_oscillators_item_0_settings")
        editor.wait_for_visible("configPopup", timeout_s=3.0)
        try:
            el = editor.get_element(CONFIG_DROPDOWN)
            assert el is not None
            assert el.extra.get("numItems", 0) >= 2, "at least Default and Vector Scope presets expected"
        finally:
            editor.click("configPopup_closeBtn")
            editor.wait_for_not_visible("configPopup", timeout_s=3.0)

    def test_selecting_vector_scope_updates_dropdown(self, editor: MultiScoperTestClient, oscillator: str):
        """Bug caught: preset selection label doesn't update on state
        change (user thinks selection was ignored)."""
        editor.click("sidebar_oscillators_item_0_settings")
        editor.wait_for_visible("configPopup", timeout_s=3.0)
        try:
            editor.select_dropdown_item(CONFIG_DROPDOWN, "vector_scope")
            editor.wait_until(
                lambda: editor.get_element(CONFIG_DROPDOWN).extra.get("selectedId") == "vector_scope",
                timeout_s=3.0,
                desc="visual preset to become vector_scope",
            )
        finally:
            # Restore.
            editor.select_dropdown_item(CONFIG_DROPDOWN, "default")
            editor.click("configPopup_closeBtn")
            editor.wait_for_not_visible("configPopup", timeout_s=3.0)

    def test_preset_change_only_affects_target_oscillator(self, editor: MultiScoperTestClient, source_id: str):
        """Bug caught: changing preset on one oscillator accidentally
        broadcasts to all.  Create two oscs, change preset on the
        first, verify the second's colour is untouched."""
        assert editor.add_oscillator(source_id, name="A", colour="#FF0000")
        id_b = editor.add_oscillator(source_id, name="B", colour="#00FF00")
        editor.wait_for_oscillator_count(2, timeout_s=3.0)
        colour_b_before = editor.get_oscillator_by_id(id_b)["colour"]

        # Open first osc popup and change preset.
        editor.click("sidebar_oscillators_item_0_settings")
        editor.wait_for_visible("configPopup", timeout_s=3.0)
        editor.select_dropdown_item(CONFIG_DROPDOWN, "vector_scope")
        editor.wait_until(
            lambda: editor.get_element(CONFIG_DROPDOWN).extra.get("selectedId") == "vector_scope",
            timeout_s=3.0,
            desc="preset change committed",
        )
        editor.click("configPopup_closeBtn")
        editor.wait_for_not_visible("configPopup", timeout_s=3.0)

        colour_b_after = editor.get_oscillator_by_id(id_b)["colour"]
        assert colour_b_after == colour_b_before, (
            f"B's colour changed because of A's preset selection: before={colour_b_before!r}, after={colour_b_after!r}"
        )


class TestVisualPresetInAddDialog:
    def test_add_dialog_preset_dropdown_populated(self, editor: MultiScoperTestClient):
        editor.click("sidebar_addOscillator")
        editor.wait_for_visible("addOscillatorDialog", timeout_s=3.0)
        try:
            el = editor.get_element(ADD_DROPDOWN)
            assert el is not None
            assert el.extra.get("numItems", 0) >= 2
        finally:
            editor.click("addOscillatorDialog_cancelBtn")
            editor.wait_for_not_visible("addOscillatorDialog", timeout_s=3.0)


class TestTraceStyles:
    """The registered shaders are trace styles a user picks from the visual preset dropdown."""

    def test_every_trace_style_is_listed(self, editor: MultiScoperTestClient, oscillator: str):
        """Bug caught: Neon Glow, Dual Outline and Gradient Fill were built but no preset used them."""
        editor.click("sidebar_oscillators_item_0_settings")
        editor.wait_for_visible("configPopup", timeout_s=3.0)
        try:
            items = editor.get_element(CONFIG_DROPDOWN).extra.get("items", [])
            listed = {item.get("id"): item.get("text") for item in items}
            for preset_id, name in TRACE_STYLES.items():
                assert listed.get(preset_id) == name, f"{name} missing from the preset dropdown: {listed}"
        finally:
            editor.click("configPopup_closeBtn")
            editor.wait_for_not_visible("configPopup", timeout_s=3.0)

    @pytest.mark.parametrize("preset_id", list(TRACE_STYLES))
    def test_chosen_style_draws_and_survives_a_reload(
        self, editor: MultiScoperTestClient, oscillator: str, preset_id: str, tmp_path: Path
    ):
        """Bug caught: the preset changed but the waveform kept drawing with the basic shader,
        or the style was lost when the session was reloaded."""
        _choose_preset(editor, preset_id)
        editor.wait_until(
            lambda: editor.get_displayed_waveform()["shaderId"] == preset_id,
            timeout_s=3.0,
            desc=f"the waveform drawing with {preset_id}",
        )

        state = StateManager(editor)
        state.save_load_roundtrip(str(tmp_path / "styled.xml"), expected_osc_count=1)
        assert editor.get_oscillators()[0]["visualPresetId"] == preset_id
        editor.wait_until(
            lambda: editor.get_displayed_waveform()["shaderId"] == preset_id,
            timeout_s=3.0,
            desc=f"the reloaded waveform drawing with {preset_id}",
        )

    @pytest.mark.parametrize("gpu", [False, True], ids=["software", "gpu"])
    def test_gradient_fill_fills_between_the_trace_and_the_centre_line(
        self, options_section: MultiScoperTestClient, source_id: str, tmp_path: Path, gpu: bool
    ):
        """Bug caught: a style that only swaps an id, with nothing different on screen."""
        c = options_section
        c.add_oscillator(source_id, name="Filled", mode="Mono")
        c.wait_for_oscillator_count(1, timeout_s=3.0)
        assert c.toggle(AUTO_SCALE_TOGGLE, False)
        assert c.set_track_audio(0, waveform="dc", amplitude=0.6)
        c.transport_play()
        shot = tmp_path / "fill.png"

        try:
            c.wait_until(
                lambda: abs(c.get_displayed_waveform()["displayedPeaks"]["primary"] - 0.6) < 0.02,
                timeout_s=5.0,
                desc="the flat trace at the DC level",
            )
            c.wait_for_new_audio()
            if gpu:
                assert c.toggle(GPU_TOGGLE, True)
                c.wait_until(
                    lambda: (c.get_diagnostic_snapshot() or {}).get("gui", {}).get("gpu", {}).get("engineReady"),
                    timeout_s=5.0,
                    desc="GL render engine ready",
                )
            waveform = c.get_displayed_waveform()
            plot = waveform["editorBounds"]
            centre = plot["y"] + plot["h"] / 2
            top = centre - waveform["displayedPeaks"]["primary"] * waveform["signalScale"] * plot["h"] / 2
            # The middle third of the span from the flat trace down to the centre line
            between = {
                "x": plot["x"] + 10,
                "w": plot["w"] - 20,
                "y": round(top + (centre - top) / 3),
                "h": max(1, round((centre - top) / 3)),
            }

            def median_luma() -> float:
                result = c.capture_window(str(shot), between)
                assert result is not None, "screenshot failed"
                return _luma(result["probe"])

            c.wait_until(
                lambda: median_luma() < 40,
                timeout_s=5.0,
                desc="the default style leaving the area under the flat trace empty",
            )
            empty = median_luma()
            _choose_preset(c, "gradient_fill")
            c.wait_until(
                lambda: median_luma() > empty + 20,
                timeout_s=5.0,
                desc=f"the area under the trace filled (empty luma {empty:.0f})",
            )
        finally:
            if gpu:
                c.toggle(GPU_TOGGLE, False)
            c.transport_stop()
            shot.unlink(missing_ok=True)

    def test_vector_scope_keeps_a_busy_trace_readable_on_the_gpu(
        self, options_section: MultiScoperTestClient, source_id: str, tmp_path: Path
    ):
        """Bug caught: on the GPU, Vector Scope turned a busy trace into a solid speckled block.
        Its trails smeared the rolling display across the whole band, its bloom summed six blur
        levels into a glow several times the trace's own light, the film grain exploded on that
        HDR light and the trace shader wrote coverage above 1. The software renderer drew lines."""
        c = options_section
        c.add_oscillator(source_id, name="Busy", mode="Mono")
        c.wait_for_oscillator_count(1, timeout_s=3.0)
        assert c.toggle(AUTO_SCALE_TOGGLE, False)
        # 110 cycles in the 500 ms window: lines about 8 px apart, as dense as real music gets
        assert c.set_track_audio(0, waveform="sine", frequency=220.0, amplitude=0.8)
        c.transport_play()
        shot = tmp_path / "busy.png"

        try:
            c.wait_until(
                lambda: c.get_displayed_waveform()["displayedPeaks"]["primary"] > 0.7, timeout_s=5.0, desc="the trace"
            )
            assert c.toggle(GPU_TOGGLE, True)
            c.wait_until(
                lambda: (c.get_diagnostic_snapshot() or {}).get("gui", {}).get("gpu", {}).get("engineReady"),
                timeout_s=5.0,
                desc="GL render engine ready",
            )
            waveform = c.get_displayed_waveform()
            plot = waveform["editorBounds"]
            centre = plot["y"] + plot["h"] / 2
            # Where the sine crosses the centre line its lines are steep and the gaps between them widest
            crossings = {
                "x": plot["x"] + plot["w"] // 4,
                "w": plot["w"] // 2,
                "y": round(centre - plot["h"] / 16),
                "h": round(plot["h"] / 8),
            }
            # Above the trace's peaks: nothing is drawn there
            above = {
                "x": plot["x"] + plot["w"] // 4,
                "w": plot["w"] // 2,
                "y": plot["y"] + 4,
                "h": round(plot["h"] / 20),
            }

            def worst(probe: dict) -> dict:
                """Brightest median over a few frames, so one lucky frame cannot pass."""
                samples = []
                for _ in range(4):
                    result = c.capture_window(str(shot), probe)
                    assert result is not None, "screenshot failed"
                    assert result["method"] == "nativeWindow", "a component snapshot cannot see OpenGL output"
                    samples.append(result["probe"])
                return max(samples, key=_luma)

            c.wait_for_new_audio()
            plain_lines, plain_above = worst(crossings), worst(above)
            _choose_preset(c, "vector_scope")
            c.wait_until(
                lambda: c.get_oscillators()[0]["visualPresetId"] == "vector_scope",
                timeout_s=3.0,
                desc="Vector Scope applied",
            )
            c.wait_for_new_audio()
            glowing_lines, glowing_above = worst(crossings), worst(above)

            assert _luma(glowing_lines) < _luma(plain_lines) + 40, (
                f"the glow fills the gaps between the lines: {glowing_lines} vs plain {plain_lines}"
            )
            assert glowing_lines["g"] > max(glowing_lines["r"], glowing_lines["b"]) + 20, (
                f"the busy band lost the trace's colour (grey or white): {glowing_lines}"
            )
            assert _luma(glowing_above) < _luma(plain_above) + 12, (
                f"the glow spills over the empty plot: {glowing_above} vs plain {plain_above}"
            )
        finally:
            c.toggle(GPU_TOGGLE, False)
            c.transport_stop()
            shot.unlink(missing_ok=True)
