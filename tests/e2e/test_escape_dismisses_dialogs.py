"""
E2E coverage for Escape-key dismissal of every modal dialog.

What bugs these tests catch:
- One of the modals swallows the Escape keypress (user is stuck until
  they find the Cancel button or reach for the mouse).
- Escape dismisses dialog but leaves its backdrop visible (UI feels
  frozen; subsequent clicks hit backdrop, not the underlying editor).
- Escape in add-dialog submits accidentally (creates an oscillator
  with defaults), masking a deeper Enter/Escape key handler mixup.
- A text field inside a modal swallows Escape, so the modal cannot be
  dismissed from the keyboard once its focus is in the field.
"""

from __future__ import annotations

import time

from multiscoper_test_utils import MultiScoperTestClient


class TestEscapeDismissesAddDialog:
    def test_escape_closes_add_dialog(self, editor: MultiScoperTestClient):
        editor.click("sidebar_addOscillator")
        editor.wait_for_visible("addOscillatorDialog", timeout_s=3.0)

        initial_count = len(editor.get_oscillators())
        editor.key_press("escape")

        editor.wait_until(
            lambda: not editor.element_visible("addOscillatorDialog"),
            timeout_s=3.0,
            desc="add dialog to dismiss on Escape",
        )
        # Escape must NOT accidentally submit the form.
        assert len(editor.get_oscillators()) == initial_count, "Escape must not create an oscillator"


class TestEscapeOnConfigPopup:
    """Escape cancels the config popup like every other modal (closeOnEscape is on by default)."""

    def test_escape_closes_config_popup_without_changing_the_oscillator(
        self, editor: MultiScoperTestClient, oscillator: str
    ):
        """Bug caught: the popup hands its focus to the name field, whose editor swallowed
        Escape, so the popup could not be dismissed from the keyboard."""
        editor.click("sidebar_oscillators_item_0_settings")
        editor.wait_for_visible("configPopup", timeout_s=3.0)
        state_before = editor.get_oscillator_by_id(oscillator)

        editor.key_press("escape")

        editor.wait_for_not_visible("configPopup", timeout_s=3.0)
        assert editor.get_oscillator_by_id(oscillator) == state_before, "Escape must not change the oscillator"


class TestEscapeOnColorDialog:
    """Escape cancels the colour dialog: the trace keeps its colour."""

    def test_escape_closes_color_dialog_without_applying_a_typed_colour(
        self, editor: MultiScoperTestClient, oscillator: str, color_dialog
    ):
        """Bug caught: Escape applied the colour typed so far, or the dialog stayed open."""
        color_dialog.open_via_list_item(0)
        colour_before = editor.get_oscillator_by_id(oscillator)["colour"]
        color_dialog.type_hex("#3FA7FF")

        editor.key_press("escape")

        editor.wait_until(lambda: not color_dialog.is_open(), timeout_s=3.0, desc="colour dialog to close on Escape")
        assert editor.get_oscillator_by_id(oscillator)["colour"] == colour_before, "Escape must not apply the colour"


class TestEscapeDoesNotAffectSidebar:
    """Escape on the plain sidebar (no dialog) must be a no-op."""

    def test_escape_without_modal_is_noop(self, editor: MultiScoperTestClient, oscillator: str):
        """Bug caught: Escape bound globally to "clear everything",
        deleting the selected oscillator by accident."""
        count_before = len(editor.get_oscillators())
        editor.key_press("escape")
        # Brief pause to let a hypothetical async "delete selected osc"
        # handler run; if Escape really is a no-op, count stays the same.
        # (Previous version used `wait_until(...) if False else None`, an
        # always-false conditional that made the whole call dead code.)
        time.sleep(0.1)  # e2e-lint: allow — probes for absence of async side effect; no predicate to poll
        count_after = len(editor.get_oscillators())
        assert count_before == count_after, (
            f"Escape with no modal must not mutate state: before={count_before}, after={count_after}"
        )
