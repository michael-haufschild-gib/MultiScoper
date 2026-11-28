"""
E2E: the OpenGL path shows the same colours as the software renderer.

What bugs these tests catch:
- GL context created without a core profile: the GLSL 3.30 shaders fail to
  compile and GPU mode renders nothing (engineReady false, version < 3.3).
- Theme colours entering the linear-light pipeline without being decoded, or a
  tone curve that remaps LDR colours: the GPU plot background drifts from the
  theme (dark themes washed out to grey-blue, white backgrounds dimmed to grey).
- The GL stroke folding over itself at sharp turns: bright core-coloured chevrons
  stuck out up to a glow width beyond the peaks of sharp-cornered waves.
"""

import math
from pathlib import Path

import pytest
from multiscoper_test_utils import MultiScoperTestClient

GPU_TOGGLE = "sidebar_options_gpuRenderingToggle"
GRID_TOGGLE = "sidebar_options_gridToggle"
AUTO_SCALE_TOGGLE = "sidebar_options_autoScaleToggle"
HOLD_BUTTON = "pane_holdBtn"
THEME_DD = "sidebar_options_themeDropdown"
# Dithering in the final blit moves single pixels by 1 LSB; the median absorbs
# most of it. The pre-fix pipeline was off by 24+ on every theme.
TOLERANCE = 3


def _gpu_status(c: MultiScoperTestClient) -> dict:
    snapshot = c.get_diagnostic_snapshot() or {}
    return snapshot.get("gui", {}).get("gpu", {})


def _displayed_peak(c: MultiScoperTestClient) -> float:
    snapshot = c.get_diagnostic_snapshot() or {}
    panes = snapshot.get("gui", {}).get("panes", [])
    waveforms = panes[0].get("waveforms", []) if panes else []
    return waveforms[0].get("peakLevel", 1.0) if waveforms else 1.0


def _plot_probe(c: MultiScoperTestClient) -> dict:
    """Upper-middle band of the first plot: clear of the centre trace and labels."""
    snapshot = c.get_diagnostic_snapshot()
    assert snapshot is not None, "diagnostic snapshot unavailable"
    plot = snapshot["gui"]["panes"][0]["waveforms"][0]["editorBounds"]
    return {
        "x": plot["x"] + plot["w"] * 2 // 5,
        "y": plot["y"] + plot["h"] // 6,
        "w": plot["w"] // 5,
        "h": plot["h"] // 8,
    }


def _stable_background(c: MultiScoperTestClient, path: Path, probe: dict) -> tuple:
    """Sample until two consecutive frames agree, so a frame still in flight can't decide."""
    previous = None
    for _ in range(10):
        shot = c.capture_window(str(path), probe)
        assert shot is not None, "screenshot failed"
        assert shot["method"] == "nativeWindow", (
            "need a native window capture: a component snapshot cannot see OpenGL output"
        )
        rgb = (shot["probe"]["r"], shot["probe"]["g"], shot["probe"]["b"])
        if rgb == previous:
            return rgb
        previous = rgb
    return previous


@pytest.mark.parametrize("theme", ["Dark Professional", "Light Mode"])
def test_gpu_plot_background_matches_software(
    options_section: MultiScoperTestClient, source_id: str, theme: str, tmp_path: Path
):
    c = options_section
    c.add_oscillator(source_id, name="Fidelity")
    c.wait_for_oscillator_count(1, timeout_s=3.0)
    # A flat trace on the centre line leaves the sampled band showing pure background.
    c.set_track_audio(0, waveform="silence", amplitude=0.0)
    c.transport_play()
    c.wait_until(lambda: _displayed_peak(c) < 0.01, timeout_s=5.0, desc="plot to go flat")
    c.toggle(GRID_TOGGLE, False)
    assert c.select_dropdown_item(THEME_DD, theme)
    c.wait_until(
        lambda: c.get_element(THEME_DD).extra.get("selectedId") == theme,
        timeout_s=3.0,
        desc=f"theme to be {theme}",
    )
    probe = _plot_probe(c)
    shot = tmp_path / "plot.png"

    try:
        software = _stable_background(c, shot, probe)

        assert c.toggle(GPU_TOGGLE, True)
        c.wait_until(lambda: _gpu_status(c).get("engineReady"), timeout_s=5.0, desc="GL render engine ready")
        status = _gpu_status(c)
        assert status["coreProfile"], f"GLSL 3.30 needs a core profile, got {status}"
        assert (status["glMajor"], status["glMinor"]) >= (3, 3), f"GL {status['glMajor']}.{status['glMinor']}"

        gpu = _stable_background(c, shot, probe)
        assert all(abs(g - s) <= TOLERANCE for g, s in zip(gpu, software, strict=False)), (
            f"{theme}: GPU plot background {gpu} differs from software {software}"
        )
    finally:
        c.toggle(GPU_TOGGLE, False)
        c.transport_stop()
        shot.unlink(missing_ok=True)


def _luma(rgb: dict) -> float:
    return 0.2126 * rgb["r"] + 0.7152 * rgb["g"] + 0.0722 * rgb["b"]


def _brightest(c: MultiScoperTestClient, path: Path, probe: dict) -> dict:
    shot = c.capture_window(str(path), probe)
    assert shot is not None, "screenshot failed"
    assert shot["method"] == "nativeWindow", "a component snapshot cannot see OpenGL output"
    return shot["probe"]["brightest"]


def test_gpu_trace_has_no_spikes_beyond_its_peaks(
    options_section: MultiScoperTestClient, source_id: str, tmp_path: Path
):
    c = options_section
    c.add_oscillator(source_id, name="Corners", mode="Mono")
    c.wait_for_oscillator_count(1, timeout_s=3.0)
    assert c.toggle(AUTO_SCALE_TOGGLE, False)
    # A triangle wave turns sharply at every peak and, unlike a square, does not ring past it
    c.set_track_audio(0, waveform="triangle", frequency=200.0, amplitude=0.8)
    c.transport_play()
    shot = tmp_path / "corners.png"
    held = False

    try:
        c.wait_until(
            lambda: c.get_displayed_waveform()["displayedPeaks"]["primary"] > 0.5, timeout_s=5.0, desc="the trace"
        )
        # Until the triangle fills the window, earlier audio shares the screen and its peaks may be
        # only a sliver at the edge
        c.wait_for_new_audio()
        # Hold the display so the peak read here is the one the screenshots show
        c.click(HOLD_BUTTON)
        c.wait_until(lambda: c.get_displayed_waveform()["holdDisplay"], timeout_s=3.0, desc="display held")
        held = True
        assert c.toggle(GPU_TOGGLE, True)
        c.wait_until(lambda: _gpu_status(c).get("engineReady"), timeout_s=5.0, desc="GL render engine ready")

        waveform = c.get_displayed_waveform()
        plot, line_width = waveform["editorBounds"], waveform["lineWidth"]
        peak = waveform["displayedPeaks"]["primary"]
        # One mono lane: a level v is drawn at centre - v * signalScale * height / 2
        top = plot["y"] + plot["h"] / 2 - peak * waveform["signalScale"] * plot["h"] / 2
        across = {"x": plot["x"] + 10, "w": plot["w"] - 20}
        on_line = {**across, "y": math.floor(top) - 1, "h": 3}
        # Clear of the core (under half a line width from the line), inside the glow's reach
        above = {**across, "y": round(top - 3 * line_width), "h": max(1, round(1.5 * line_width))}

        c.wait_until(lambda: _luma(_brightest(c, shot, on_line)) > 64, timeout_s=5.0, desc="the GL trace drawn")
        core = _luma(_brightest(c, shot, on_line))
        beyond = _luma(_brightest(c, shot, above))
        assert beyond < 0.5 * core, (
            f"something as bright as the trace ({beyond:.0f} vs core {core:.0f}) is drawn "
            f"{1.5 * line_width:.1f}-{3 * line_width:.1f} px above its peaks"
        )
    finally:
        c.toggle(GPU_TOGGLE, False)
        if held:
            c.click(HOLD_BUTTON)
        c.transport_stop()
        shot.unlink(missing_ok=True)
