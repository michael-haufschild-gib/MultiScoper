"""
Pytest fixtures for MultiScoper E2E tests.

Fixture hierarchy:
  client              -- session-scoped HTTP client, connected to the harness
  harness_capabilities -- session-scoped probe of available features
  editor              -- function-scoped: resets state, opens editor, yields, closes
  oscillator          -- function-scoped: creates one oscillator, yields its ID
  transport           -- function-scoped: ensures transport is playing

Page objects (function-scoped):
  sidebar_page        -- SidebarPage for sidebar interactions
  config_popup_page   -- ConfigPopup for config popup interactions
  timing_page         -- TimingSection for timing section interactions
  options_page        -- OptionsSection for options section interactions
  state_mgr           -- StateManager for state save/load/reset
  transport_ctrl      -- TransportControl for play/stop operations
"""

import pytest
from multiscoper_test_utils import HarnessConnectionError, HarnessCrashedError, MultiScoperTestClient
from page_objects import (
    AddOscillatorDialog,
    ColorDialogPage,
    ConfigPopup,
    OptionsSection,
    PaneActionBarPage,
    SelectPaneDialogPage,
    SidebarPage,
    StateManager,
    StatsOverlayPage,
    TimingSection,
    TransportControl,
)

# ---------------------------------------------------------------------------
# Core UI elements that MUST exist when the editor is open.
# If any of these are missing, the harness or plugin is broken -- not "optional."
# Tests should assert on these, never skip.
# ---------------------------------------------------------------------------

CORE_ELEMENTS = frozenset(
    {
        "sidebar",
        "sidebar_addOscillator",
        "sidebar_timing",
        "sidebar_options",
    }
)

# Elements that MUST be registered after an oscillator is added.
# These are not optional -- they are fundamental to the plugin's UI contract.
OSCILLATOR_ITEM_ELEMENTS = frozenset(
    {
        "sidebar_oscillators_item_0",
        "sidebar_oscillators_item_0_settings",
        "sidebar_oscillators_item_0_delete",
    }
)


# ---------------------------------------------------------------------------
# Session-scoped: one client for the entire pytest run
# ---------------------------------------------------------------------------


@pytest.fixture(scope="session")
def client() -> MultiScoperTestClient:
    """Connect to the test harness once per session."""
    c = MultiScoperTestClient()
    try:
        c.wait_for_harness(max_retries=15, delay=1.0)
    except HarnessConnectionError:
        pytest.fail("Test harness not running on localhost:8765")
    return c


@pytest.fixture(scope="session")
def harness_capabilities(client: MultiScoperTestClient) -> dict:
    """
    Probe the harness once to discover which optional features are available.

    Returns a dict of capability flags so tests can fail with a clear reason
    when optional features are unavailable. Core features are verified via
    assertion -- only genuinely optional features get entries here.
    """
    caps = {}

    # Open editor to probe UI elements
    client.open_editor()

    # Verify core elements exist (fail fast if harness is fundamentally broken)
    element_ids = client.get_registered_element_ids()
    for core_id in CORE_ELEMENTS:
        assert core_id in element_ids, (
            f"Core element '{core_id}' not registered. "
            f"The test harness or plugin build is broken. "
            f"Registered: {len(element_ids)} elements."
        )

    # Probe optional features
    caps["has_diagnostic_snapshot"] = client.get_diagnostic_snapshot() is not None
    caps["has_metrics"] = client.metrics_current() is not None
    caps["has_state_save"] = True  # Will be checked when first used
    caps["has_pane_add"] = True  # Will be checked when first used

    # Verify oscillator item elements register correctly when an oscillator exists.
    # This catches a category of bugs where the sidebar list item renders but
    # does not register child elements in the test harness element registry.
    sources = client.get_sources()
    if sources:
        osc_id = client.add_oscillator(sources[0]["id"], name="Capability Probe")
        if osc_id:
            try:
                client.wait_for_element("sidebar_oscillators_item_0", timeout_s=5.0)
                element_ids = client.get_registered_element_ids()
                for item_id in OSCILLATOR_ITEM_ELEMENTS:
                    assert item_id in element_ids, (
                        f"Core oscillator element '{item_id}' not registered after "
                        f"adding an oscillator. The element registry is broken. "
                        f"Registered: {len(element_ids)} elements."
                    )
            finally:
                client.reset_state()
                client.wait_until(
                    lambda: len(client.get_oscillators()) == 0,
                    timeout_s=3.0,
                    desc="capability probe cleanup",
                )

    client.close_editor()
    return caps


@pytest.fixture(autouse=True)
def _abort_on_harness_crash(client: MultiScoperTestClient):
    """Abort the entire test session immediately if the harness has crashed."""
    try:
        yield
    except HarnessCrashedError:
        pytest.exit(
            "HARNESS CRASHED — aborting test session. Check ~/Library/Logs/DiagnosticReports/ for crash details.",
            returncode=99,
        )


@pytest.fixture(scope="session")
def _assertion_watermark() -> dict:
    """Highest JUCE assertion number already attributed to a test."""
    return {"seen": 0}


def _describe(assertions: list) -> str:
    return "\n  ".join(a["message"] for a in assertions[:10])


@pytest.fixture(autouse=True)
def _fail_on_juce_assertions(request, client: MultiScoperTestClient, _assertion_watermark: dict):
    """A failed jassert in the harness (plugin or harness code) fails the test
    during which it fired, instead of only reaching the harness log.

    Assertions fired outside any test (harness start-up, between tests) fail
    the next test, so none go unreported. Tests that violate a precondition on
    purpose carry @pytest.mark.expects_juce_assertion, which instead requires
    one to fire.
    """
    start = client.get_juce_assertions(after=_assertion_watermark["seen"])
    if start is None:
        pytest.fail("Harness did not answer /diagnostic/assertions — rebuild MultiScoperTestHarness")
    earlier = start["assertions"]
    _assertion_watermark["seen"] = start["count"]
    yield
    end = client.get_juce_assertions(after=start["count"])
    if end is None:
        return  # Harness gone: _abort_on_harness_crash reports it
    _assertion_watermark["seen"] = end["count"]
    fired = end["assertions"]

    problems = []
    if earlier:
        problems.append(
            f"{len(earlier)} JUCE assertion(s) failed before this test started "
            f"(harness start-up or between tests):\n  {_describe(earlier)}"
        )
    if request.node.get_closest_marker("expects_juce_assertion"):
        if not fired:
            problems.append("Expected a JUCE assertion (violated precondition), but none fired")
    elif fired:
        problems.append(f"{len(fired)} JUCE assertion(s) failed in the harness during this test:\n  {_describe(fired)}")
    if problems:
        pytest.fail("\n".join(problems))


# ---------------------------------------------------------------------------
# Function-scoped: clean state + editor open/close per test
# ---------------------------------------------------------------------------


@pytest.fixture
def editor(client: MultiScoperTestClient):
    """
    Open editor, then reset state so tests start clean.

    Order matters: PluginEditor's constructor auto-creates a default
    oscillator + pane when state is empty (createDefaultOscillatorIfNeeded).
    By opening first, then resetting, we remove that default without it
    being re-created.
    """
    client.open_editor()
    client.reset_state()
    client.wait_until(
        lambda: len(client.get_oscillators()) == 0,
        timeout_s=3.0,
        desc="state reset to complete",
    )
    yield client
    client.close_editor()


@pytest.fixture
def source_id(editor: MultiScoperTestClient) -> str:
    """Return track 0's source ID.

    Depends on ``editor`` to ensure the editor is open before querying
    track info — sources are only registered after prepareToPlay and
    the editor being visible.

    Tests that call ``set_track_audio(0, ...)`` expect the oscillator to be
    bound to track 0's audio pipeline.
    """
    track_info = editor.get_track_info(0)
    if track_info and "sourceId" in track_info:
        return track_info["sourceId"]
    # Fallback: first listed source
    sources = editor.get_sources()
    if not sources:
        pytest.fail("No audio sources available in test harness")
    return sources[0]["id"]


@pytest.fixture
def oscillator(editor: MultiScoperTestClient, source_id: str) -> str:
    """
    Create a single oscillator and return its ID.
    Editor is already open via the ``editor`` fixture.
    """
    osc_id = editor.add_oscillator(source_id, name="Test Oscillator")
    assert osc_id is not None, "Failed to add oscillator via state API"
    # Wait for UI to register the list item — the state API returns before
    # the async UI refresh runs, so allow time for the message thread to
    # process the queued refreshPanels callback.
    editor.wait_for_element("sidebar_oscillators_item_0", timeout_s=5.0)
    return osc_id


def _make_oscillators(client: MultiScoperTestClient, source_id: str, count: int) -> list[str]:
    """Helper to create N oscillators and wait for their UI elements."""
    colours = ["#00FF00", "#00BFFF", "#FF6B6B", "#FFD93D", "#FF00FF"]
    ids = []
    for i in range(count):
        osc_id = client.add_oscillator(
            source_id,
            name=f"Oscillator {i + 1}",
            colour=colours[i % len(colours)],
        )
        assert osc_id is not None, f"Failed to add oscillator {i + 1}"
        ids.append(osc_id)
    # The last list item and the first item's controls must be registered.
    client.wait_for_element(f"sidebar_oscillators_item_{count - 1}", timeout_s=5.0)
    client.wait_for_element("sidebar_oscillators_item_0_delete", timeout_s=5.0)
    return ids


@pytest.fixture
def two_oscillators(editor: MultiScoperTestClient, source_id: str) -> list[str]:
    """Create 2 oscillators and return their IDs."""
    return _make_oscillators(editor, source_id, 2)


@pytest.fixture
def three_oscillators(editor: MultiScoperTestClient, source_id: str) -> list[str]:
    """Create 3 oscillators and return their IDs."""
    return _make_oscillators(editor, source_id, 3)


@pytest.fixture
def transport_playing(client: MultiScoperTestClient):
    """Ensure transport is playing before the test, stop after."""
    client.transport_play()
    client.wait_until(client.is_playing, timeout_s=2.0, desc="transport to start")
    yield client
    client.transport_stop()


@pytest.fixture
def timing_section(editor: MultiScoperTestClient) -> MultiScoperTestClient:
    """Expand the timing accordion section. Requires editor to be open."""
    timing_id = "sidebar_timing"
    assert editor.element_exists(timing_id), "Core element 'sidebar_timing' must be registered when editor is open"
    editor.click(timing_id)
    # Wait for any timing content element to appear as a sentinel
    sentinels = [
        "sidebar_timing_modeToggle",
        "sidebar_timing_intervalField",
        "sidebar_timing_modeToggle_time",
    ]
    editor.wait_until(
        lambda: any(editor.element_exists(s) for s in sentinels),
        timeout_s=2.0,
        desc="timing section controls to register",
    )
    return editor


@pytest.fixture
def options_section(editor: MultiScoperTestClient) -> MultiScoperTestClient:
    """Expand the options accordion section. Requires editor to be open."""
    options_id = "sidebar_options"
    assert editor.element_exists(options_id), "Core element 'sidebar_options' must be registered when editor is open"
    editor.click(options_id)
    sentinels = [
        "sidebar_options_themeDropdown",
        "sidebar_options_gpuRenderingToggle",
    ]
    editor.wait_until(
        lambda: any(editor.element_exists(s) for s in sentinels),
        timeout_s=2.0,
        desc="options section controls to register",
    )
    return editor


@pytest.fixture
def config_popup(editor: MultiScoperTestClient, oscillator: str):
    """
    Open the config popup for the first oscillator.
    Yields (client, oscillator_id). Closes popup on teardown.
    """
    SidebarPage(editor).open_settings(0)
    yield editor, oscillator
    popup = ConfigPopup(editor)
    if popup.is_open():  # a test may already have closed it
        popup.close()


@pytest.fixture
def two_panes(editor: MultiScoperTestClient, source_id: str):
    """
    Create two panes: the auto-created default and a manually added second.
    Returns (pane1_id, pane2_id). Requires editor fixture.
    """
    osc_id = editor.add_oscillator(source_id, name="TwoPane Setup")
    assert osc_id is not None
    editor.wait_for_oscillator_count(1, timeout_s=3.0)

    panes = editor.get_panes()
    assert len(panes) >= 1, "First oscillator should auto-create a pane"
    pane1_id = panes[0]["id"]

    pane2_id = editor.add_pane("Second Pane")
    if pane2_id is None:
        pytest.fail("Pane add API not available")

    return pane1_id, pane2_id


@pytest.fixture
def playing_oscillator(editor: MultiScoperTestClient, source_id: str):
    """
    Create an oscillator with transport playing and sine audio active.
    Yields (client, oscillator_id). Stops transport on teardown.
    """
    osc_id = editor.add_oscillator(source_id, name="Playing Oscillator")
    assert osc_id is not None, "Failed to add oscillator"
    editor.wait_for_oscillator_count(1, timeout_s=3.0)

    editor.transport_play()
    editor.wait_until(editor.is_playing, timeout_s=2.0, desc="transport to start")
    editor.set_track_audio(0, waveform="sine", frequency=440.0, amplitude=0.8)
    editor.wait_for_waveform_data(pane_index=0, timeout_s=5.0)

    yield editor, osc_id

    editor.transport_stop()


@pytest.fixture
def saved_state_path(editor: MultiScoperTestClient, source_id: str, tmp_path):
    """
    Create a non-trivial state (2 oscillators with different properties),
    save it, and return (client, file_path, oscillator_ids).
    The state is NOT reset — caller decides when to reset and reload.
    """
    id1 = editor.add_oscillator(source_id, name="Saved Osc A", colour="#FF0000", mode="Mono")
    id2 = editor.add_oscillator(source_id, name="Saved Osc B", colour="#00FF00", mode="Mid")
    assert id1
    assert id2
    editor.wait_for_oscillator_count(2, timeout_s=3.0)

    editor.update_oscillator(id1, visible=False, opacity=0.7, lineWidth=3.0)

    path = str(tmp_path / "multiscoper_e2e_fixture_state.xml")
    assert editor.save_state(path), "state save failed"

    return editor, path, [id1, id2]


# ---------------------------------------------------------------------------
# Page object fixtures
# ---------------------------------------------------------------------------


@pytest.fixture
def sidebar_page(editor: MultiScoperTestClient) -> SidebarPage:
    """Sidebar page object for the current editor session."""
    return SidebarPage(editor)


@pytest.fixture
def add_dialog(editor: MultiScoperTestClient) -> AddOscillatorDialog:
    """Add oscillator dialog page object."""
    return AddOscillatorDialog(editor)


@pytest.fixture
def config_popup_page(editor: MultiScoperTestClient) -> ConfigPopup:
    """Config popup page object."""
    return ConfigPopup(editor)


@pytest.fixture
def timing_page(editor: MultiScoperTestClient) -> TimingSection:
    """Timing section page object."""
    return TimingSection(editor)


@pytest.fixture
def options_page(editor: MultiScoperTestClient) -> OptionsSection:
    """Options section page object."""
    return OptionsSection(editor)


@pytest.fixture
def state_mgr(editor: MultiScoperTestClient) -> StateManager:
    """State manager for save/load/reset operations."""
    return StateManager(editor)


@pytest.fixture
def transport_ctrl(editor: MultiScoperTestClient) -> TransportControl:
    """Transport control for play/stop operations."""
    return TransportControl(editor)


@pytest.fixture
def pane_action_bar(editor: MultiScoperTestClient, oscillator: str) -> PaneActionBarPage:
    """Pane action bar page object. Depends on oscillator so a pane exists."""
    page = PaneActionBarPage(editor)
    editor.wait_for_element(page.HOLD_BTN, timeout_s=3.0)
    return page


@pytest.fixture
def stats_overlay_page(editor: MultiScoperTestClient) -> StatsOverlayPage:
    """Stats overlay page object (overlay may be hidden initially)."""
    return StatsOverlayPage(editor)


@pytest.fixture
def color_dialog(editor: MultiScoperTestClient) -> ColorDialogPage:
    """OscillatorColorDialog page object."""
    return ColorDialogPage(editor)


@pytest.fixture
def select_pane_dialog(editor: MultiScoperTestClient) -> SelectPaneDialogPage:
    """SelectPaneDialog page object."""
    return SelectPaneDialogPage(editor)


# ---------------------------------------------------------------------------
# Multi-instance fixtures
# ---------------------------------------------------------------------------


@pytest.fixture
def multi_editor(client: MultiScoperTestClient):
    """
    Open editors for tracks 0 and 1, reset both states.
    Yields client. Closes both editors on teardown.

    Reset sequence: open editors first (so the editor's
    auto-created default state exists), then reset each track,
    then verify both oscillators AND panes are cleared.
    """
    # Base tracks 0 and 1 must exist — if a previous test removed one
    # (e.g. test_remove_middle_track_cascade), recreate before opening.
    # add_track() may append non-contiguous indices, so retry until the
    # specific tid becomes observable rather than assuming a single call
    # makes it so.
    for tid in (0, 1):
        while client.get_track_info(tid) is None:
            created = client.add_track()
            assert created is not None, f"add_track() failed while restoring base track {tid}"
            # `created` is the JSON dict returned by add_track; pass the
            # integer trackIndex into get_track_info, not the whole dict.
            # Wait for *tid* itself to show up — add_track may append at a
            # non-contiguous slot, so observing the new track doesn't mean
            # tid is restored yet.
            created_tid = int(created["trackIndex"])
            client.wait_until(
                lambda t=tid: client.get_track_info(t) is not None,
                timeout_s=5.0,
                desc=f"base track {tid} to be observable after creating track {created_tid}",
            )
    client.open_editor(track_id=0)
    client.open_editor(track_id=1)
    client.reset_track_state(0)
    client.reset_track_state(1)
    for tid in (0, 1):
        client.wait_until(
            lambda t=tid: len(client.get_oscillators_for_track(t)) == 0 and len(client.get_panes_for_track(t)) == 0,
            timeout_s=5.0,
            desc=f"track {tid} fully reset (oscillators + panes)",
        )
    yield client
    # Teardown: stop transport, remove any dynamic tracks, close editors
    client.transport_stop()
    tracks = client.get_tracks()
    for t in tracks:
        if t.get("index", 0) >= 3:
            client.remove_track(t["index"])
    client.close_editor(track_id=0)
    client.close_editor(track_id=1)


@pytest.fixture
def track_sources(multi_editor: MultiScoperTestClient) -> dict:
    """
    Return a dict mapping track index to its source ID.
    Requires multi_editor fixture (both editors open).
    """
    sources = {}
    for track_id in (0, 1):
        info = multi_editor.get_track_info(track_id)
        assert info is not None, f"Track {track_id} info should be available"
        sources[track_id] = info["sourceId"]
    return sources


@pytest.fixture
def three_track_sources(client: MultiScoperTestClient) -> dict:
    """
    Return source IDs for all 3 default tracks.
    Does not open editors.
    """
    sources = {}
    for track_id in (0, 1, 2):
        info = client.get_track_info(track_id)
        assert info is not None, f"Track {track_id} info should be available"
        sources[track_id] = info["sourceId"]
    return sources
