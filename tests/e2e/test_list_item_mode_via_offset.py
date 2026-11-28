"""
E2E coverage for the inline mode chip group on each sidebar list row.

`sidebar_oscillators_item_N_mode` is a SegmentedButtonBar with one chip
per processing mode (Stereo/Mono/Mid/Side/Left/Right/Goniometer).  The chips share the parent's
testId and are hit-tested by x-offset.

What bugs these tests catch:
- Mode chip x-offset hit-test off by one, so clicking the leftmost
  chip picks up the second chip.
- Chip click updates the list row's visual highlight but the
  oscillator's `mode` field stays the same.
"""

from __future__ import annotations

from multiscoper_test_utils import MultiScoperTestClient, displayed_peaks_match

TONE = 0.8
MODES_IN_CHIP_ORDER = ["FullStereo", "Mono", "Mid", "Side", "Left", "Right", "Goniometer"]


class TestModeChipClicksViaOffset:
    def test_each_chip_offset_selects_its_mode(self, editor: MultiScoperTestClient, source_id: str):
        """Bug caught: chips laid out past the row edge (clipped, unclickable),
        or a hit test that maps several offsets to the same chip."""
        osc_id = editor.add_oscillator(source_id, name="ChipTest", mode="FullStereo")
        editor.wait_for_oscillator_count(1, timeout_s=3.0)

        # The chips live in the expanded (selected) row, as for a user.
        assert editor.click("sidebar_oscillators_item_0")
        mode_id = "sidebar_oscillators_item_0_mode"
        el = editor.wait_until(
            lambda: (e := editor.get_element(mode_id)) is not None and e.visible and e.width > 0 and e,
            timeout_s=3.0,
            desc="mode chips visible in the selected row",
        )
        row = editor.get_element("sidebar_oscillators_item_0")
        assert el.bounds["x"] + el.width <= row.width, "chip bar must not extend past its row"

        chip_width = el.width / len(MODES_IN_CHIP_ORDER)
        for index, expected in reversed(list(enumerate(MODES_IN_CHIP_ORDER))):
            editor.click_at_offset(mode_id, offset_x=int((index + 0.5) * chip_width), offset_y=el.height // 2)
            editor.wait_until(
                lambda expected=expected: editor.get_oscillator_by_id(osc_id).get("mode") == expected,
                timeout_s=2.0,
                desc=f"chip {index} to select {expected}",
            )


class TestModeChipAffectsWaveformRendering:
    def test_mono_chip_changes_what_the_waveform_displays(self, editor: MultiScoperTestClient, source_id: str):
        """Bug caught: a chip click updates oscillator.mode while the waveform
        keeps drawing the previous mode. With an anti-phase tone FullStereo shows
        full scale and Mono cancels to silence, so the displayed peak must collapse."""
        editor.add_oscillator(source_id, name="ChipRender", mode="FullStereo")
        editor.wait_for_oscillator_count(1, timeout_s=3.0)
        editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=TONE, stereo="antiphase")
        editor.transport_play()
        try:
            editor.wait_until(
                lambda: displayed_peaks_match(editor.get_displayed_peaks(), "FullStereo", TONE, TONE),
                timeout_s=5.0,
                desc="FullStereo to display the anti-phase tone at full scale",
            )
            assert editor.click("sidebar_oscillators_item_0")
            mode_id = "sidebar_oscillators_item_0_mode"
            el = editor.wait_until(
                lambda: (e := editor.get_element(mode_id)) is not None and e.visible and e.width > 0 and e,
                timeout_s=3.0,
                desc="mode chips visible in the selected row",
            )
            mono_index = MODES_IN_CHIP_ORDER.index("Mono")
            chip_width = el.width / len(MODES_IN_CHIP_ORDER)
            editor.click_at_offset(mode_id, offset_x=int((mono_index + 0.5) * chip_width), offset_y=el.height // 2)
            editor.wait_until(
                lambda: displayed_peaks_match(editor.get_displayed_peaks(), "Mono", 0.0, None),
                timeout_s=5.0,
                desc=f"Mono chip to cancel the anti-phase tone (last: {editor.get_displayed_peaks()})",
            )
        finally:
            editor.transport_stop()
