"""
E2E coverage for the oscillator processing modes' signal transforms.

Each mode must transform track 0's L/R signal as defined, measured on what
the waveform displays (diagnostic snapshot `displayedPeaks`, taken after the
mode is applied), not on the raw capture buffer, which no mode touches:
- FullStereo: two channels, L then R
- Mono / Mid: (L + R) / 2
- Side:       (L - R) / 2
- Left / Right: that channel alone

Stereo images make every mode distinguishable: "leftonly" (R silent) exposes
channel order and Left/Right swaps; "antiphase" (R = -L) cancels Mono/Mid and
doubles Side, which catches sign errors; "mono" (R = L) cancels Side.
"""

from __future__ import annotations

import pytest
from multiscoper_test_utils import MultiScoperTestClient, displayed_peaks_match

A = 0.8  # Test tone amplitude
SINGLE = None  # Single-channel modes have no secondary trace

CASES = [
    # mode, stereo image, displayed primary peak, displayed secondary peak
    ("FullStereo", "leftonly", A, 0.0),
    ("FullStereo", "antiphase", A, A),
    ("Mono", "antiphase", 0.0, SINGLE),
    ("Mono", "leftonly", A / 2, SINGLE),
    ("Mid", "mono", A, SINGLE),
    ("Mid", "antiphase", 0.0, SINGLE),
    ("Side", "antiphase", A, SINGLE),
    ("Side", "mono", 0.0, SINGLE),
    ("Side", "leftonly", A / 2, SINGLE),
    ("Left", "leftonly", A, SINGLE),
    ("Right", "leftonly", 0.0, SINGLE),
    ("Right", "antiphase", A, SINGLE),
]


@pytest.mark.parametrize(("mode", "image", "primary", "secondary"), CASES, ids=[f"{c[0]}-{c[1]}" for c in CASES])
def test_mode_displays_its_transform(
    editor: MultiScoperTestClient, source_id: str, mode: str, image: str, primary: float, secondary
):
    """Bug caught: a mode that computes the wrong mix (sign error in Side, Mono
    writing one channel, L/R swapped, Right reading Left) or a renderer that keeps
    the previous mode's pipeline."""
    assert editor.add_oscillator(source_id, name=f"mode_{mode}", mode=mode) is not None
    editor.wait_for_oscillator_count(1, timeout_s=3.0)
    editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=A, stereo=image)
    editor.transport_play()
    try:
        editor.wait_until(
            lambda: displayed_peaks_match(editor.get_displayed_peaks(), mode, primary, secondary),
            timeout_s=5.0,
            desc=f"{mode} of a {image} tone to display primary={primary} secondary={secondary} "
            f"(last: {editor.get_displayed_peaks()})",
        )
    finally:
        editor.transport_stop()
