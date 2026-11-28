"""
E2E coverage for the Goniometer (stereo field) processing mode and its
phase-correlation reading.

The harness tone generator can feed the right channel in phase, polarity
flipped, or silent, so each case drives real stereo material through the
plugin and reads the correlation the pane draws from /diagnostic/snapshot.

What bugs these tests catch:
- Goniometer selected but the pane keeps measuring a time-domain trace
  (no correlation reading at all).
- Correlation sign wrong: a polarity-flipped mix reads as healthy, which
  is exactly the mono-compatibility problem the meter exists to show.
- Decimation pairing L and R samples from different instants, which
  smears the reading for in-phase material.
- A stale correlation reading left behind after switching to another mode.
- The Goniometer chip missing from the config popup.
"""

from __future__ import annotations

import pytest
from multiscoper_test_utils import MultiScoperTestClient


def _waveform_for(client: MultiScoperTestClient, osc_id: str) -> dict:
    snapshot = client.get_diagnostic_snapshot() or {}
    for pane in snapshot.get("gui", {}).get("panes", []):
        for waveform in pane.get("waveforms", []):
            if waveform.get("oscillatorId") == osc_id:
                return waveform
    return {}


def _correlation(client: MultiScoperTestClient, osc_id: str) -> float | None:
    return _waveform_for(client, osc_id).get("correlation")


@pytest.fixture
def goniometer(editor: MultiScoperTestClient, source_id: str):
    """A Goniometer oscillator on track 0 with the transport running."""
    osc_id = editor.add_oscillator(source_id, name="Stereo Field", mode="Goniometer")
    assert osc_id is not None
    editor.wait_for_oscillator_count(1, timeout_s=3.0)
    editor.transport_play()
    yield editor, osc_id
    editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=0.8)
    editor.transport_stop()


def _wait_for_correlation(client, osc_id, predicate, desc: str) -> float:
    client.wait_until(
        lambda: (c := _correlation(client, osc_id)) is not None and predicate(c),
        timeout_s=5.0,
        desc=desc,
    )
    return _correlation(client, osc_id)


class TestCorrelationReading:
    def test_in_phase_material_reads_plus_one(self, goniometer):
        editor, osc_id = goniometer
        editor.set_track_audio(0, waveform="sine", frequency=220.0, amplitude=0.8, stereo="mono")
        value = _wait_for_correlation(editor, osc_id, lambda c: c > 0.95, "correlation near +1")
        assert value <= 1.0001

    def test_polarity_flip_reads_minus_one(self, goniometer):
        editor, osc_id = goniometer
        editor.set_track_audio(0, waveform="sine", frequency=220.0, amplitude=0.8, stereo="antiphase")
        value = _wait_for_correlation(editor, osc_id, lambda c: c < -0.95, "correlation near -1")
        assert value >= -1.0001

    def test_one_sided_material_reads_uncorrelated(self, goniometer):
        editor, osc_id = goniometer
        editor.set_track_audio(0, waveform="sine", frequency=220.0, amplitude=0.8, stereo="leftonly")
        _wait_for_correlation(editor, osc_id, lambda c: abs(c) < 0.05, "correlation near 0")

    def test_silence_hides_the_reading(self, goniometer):
        editor, osc_id = goniometer
        editor.set_track_audio(0, waveform="sine", frequency=220.0, amplitude=0.8, stereo="mono")
        _wait_for_correlation(editor, osc_id, lambda c: c > 0.95, "signal measured first")
        editor.set_track_audio(0, waveform="silence", amplitude=0.0)
        editor.wait_until(
            lambda: _correlation(editor, osc_id) is None,
            timeout_s=5.0,
            desc="correlation cleared while silent",
        )


class TestModeSwitching:
    def test_switching_away_clears_the_reading(self, goniometer):
        editor, osc_id = goniometer
        editor.set_track_audio(0, waveform="sine", frequency=220.0, amplitude=0.8, stereo="antiphase")
        _wait_for_correlation(editor, osc_id, lambda c: c < -0.95, "goniometer measuring")

        editor.update_oscillator(osc_id, mode="FullStereo")
        editor.wait_until(
            lambda: _waveform_for(editor, osc_id).get("processingMode") == 0 and _correlation(editor, osc_id) is None,
            timeout_s=5.0,
            desc="stereo mode without a correlation reading",
        )

    def test_popup_chip_selects_goniometer(self, editor: MultiScoperTestClient, oscillator: str):
        editor.click("sidebar_oscillators_item_0_settings")
        editor.wait_for_visible("configPopup", timeout_s=3.0)
        try:
            editor.click("configPopup_modeSelector_goniometer")
            editor.wait_until(
                lambda: editor.get_oscillator_by_id(oscillator).get("mode") == "Goniometer",
                timeout_s=3.0,
                desc="mode=Goniometer via popup chip",
            )
        finally:
            editor.click("configPopup_closeBtn")
            editor.wait_for_not_visible("configPopup", timeout_s=3.0)
