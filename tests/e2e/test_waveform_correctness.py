"""
E2E coverage for waveform data numerical correctness.

What bugs these tests catch:
- Sine at amplitude A should report peakLevel ≈ A. If the waveform
  pipeline applies an extra 0.5x somewhere, peak would be ~A/2.
- Silence should report peakLevel near 0.  Non-zero noise on silent
  input indicates a DC offset bug or uninitialized buffer.
- Changing amplitude mid-playback must propagate to peak level
  within a short window.
- Burst mode should show decay; steady sine should not.
- A mistyped test-tone name plays silence (or mono) instead of failing, so a
  test silently measures nothing.
"""

from __future__ import annotations

import pytest
from multiscoper_test_utils import MultiScoperTestClient


def _peak_after_settle(client: MultiScoperTestClient, pane_index: int = 0) -> float:
    client.wait_until(
        lambda: (wfs := client.get_waveform_for_pane(pane_index)) and wfs[0].get("hasWaveformData"),
        timeout_s=5.0,
        desc="waveform data",
    )
    # The peak meter reads the newest 1024 samples: let them all be the tone set before this call
    client.wait_for_new_audio(samples=1024)
    wfs = client.get_waveform_for_pane(pane_index)
    return max(
        wfs[0].get("peakLevelLeft", 0.0),
        wfs[0].get("peakLevelRight", 0.0),
    )


class TestTestToneNames:
    def test_an_unknown_tone_or_stereo_name_is_rejected(self, client: MultiScoperTestClient):
        assert not client.set_track_audio(0, waveform="sinee"), "an unknown waveform must fail"
        assert not client.set_track_audio(0, waveform="sine", stereo="antiphse"), "an unknown stereo image must fail"
        assert client.set_track_audio(0, waveform="DC", amplitude=0.5), "names are case-insensitive"
        assert client.get_track_info(0)["waveform"] == "dc"


class TestSineAmplitudeAccuracy:
    @pytest.mark.parametrize("amplitude", [0.2, 0.5, 0.8])
    def test_sine_peak_matches_amplitude(self, editor: MultiScoperTestClient, source_id: str, amplitude: float):
        """Peak level matches the generated sine's amplitude to 2%: the capture's
        anti-aliasing filter must pass a 440 Hz tone at unity gain (it read +3.7%
        when its taps were not normalised), and 50 captured samples per period put
        the highest sample within 0.2% of the true peak."""
        tolerance = 0.02 * amplitude
        assert editor.add_oscillator(source_id, name=f"Amp{amplitude}")
        editor.wait_for_oscillator_count(1, timeout_s=3.0)
        editor.transport_play()
        editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=amplitude)
        peak = _peak_after_settle(editor)
        editor.transport_stop()
        assert abs(peak - amplitude) < tolerance, (
            f"peak {peak:.3f} should be near amplitude {amplitude:.3f} (tolerance {tolerance})"
        )


class TestSilenceProducesLowPeak:
    def test_silence_yields_near_zero_peak(self, editor: MultiScoperTestClient, source_id: str):
        """amplitude=0 should produce peak near 0.

        Give the plugin extra time to flush any residual signal
        in the capture buffer from a prior test's audio.
        """
        editor.add_oscillator(source_id, name="Silence")
        editor.wait_for_oscillator_count(1, timeout_s=3.0)
        editor.transport_play()
        editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=0.0)
        # hasWaveformData means "audible signal", so it can never become true
        # here; wait for captured samples instead, then for the pre-silence
        # tail to leave the measured window.
        editor.wait_until(
            lambda: (wfs := editor.get_waveform_for_pane(0)) and wfs[0].get("availableSamples", 0) > 0,
            timeout_s=5.0,
            desc="captured samples",
        )
        editor.wait_until(
            lambda: (
                max(
                    editor.get_waveform_for_pane(0)[0].get("peakLevelLeft", 1.0),
                    editor.get_waveform_for_pane(0)[0].get("peakLevelRight", 1.0),
                )
                < 0.01
            ),
            timeout_s=5.0,
            desc="captured peak to fall to silence",
        )
        editor.transport_stop()


class TestAmplitudeChangeMidPlayback:
    def test_peak_tracks_amplitude_changes(self, editor: MultiScoperTestClient, source_id: str):
        editor.add_oscillator(source_id, name="Tracking")
        editor.wait_for_oscillator_count(1, timeout_s=3.0)
        editor.transport_play()

        # Low amplitude first.
        editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=0.2)
        low_peak = _peak_after_settle(editor)

        # Raise amplitude.
        editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=0.8)

        def high_peak_reached():
            wfs = editor.get_waveform_for_pane(0)
            if not wfs:
                return False
            p = max(wfs[0].get("peakLevelLeft", 0), wfs[0].get("peakLevelRight", 0))
            return p > low_peak + 0.3

        editor.wait_until(
            high_peak_reached,
            timeout_s=5.0,
            desc="peak to grow after amplitude increase",
        )
        editor.transport_stop()
