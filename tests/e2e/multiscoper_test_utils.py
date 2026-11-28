"""
MultiScoper Test Harness Client

HTTP client for driving the MultiScoper test harness. All UI automation flows through
the C++ TestHttpServer running on localhost:8765. This module provides:

  - MultiScoperTestClient: stateless HTTP client for element queries, interactions,
    state management, transport control, and condition-based waits.
  - No test assertions live here -- assertions belong in pytest test files.
"""

import time
from dataclasses import dataclass, field
from typing import Any

import requests


def settle(seconds: float, *, reason: str = "") -> None:
    """Infrastructure-side fixed-duration pause for post-event damping.

    Use only when no observable condition exists to poll (animation tails,
    GL swap chain drain, pool thread wind-down).  Lives here rather than in
    a ``test_*`` file so the e2e lint allows the underlying ``time.sleep``
    call; calling ``settle`` from test code is explicitly permitted.
    """
    _ = reason
    time.sleep(seconds)


@dataclass
class ElementInfo:
    """Snapshot of a UI element's state from the test harness registry."""

    element_id: str
    visible: bool
    enabled: bool
    bounds: dict[str, int]
    showing: bool = False
    focused: bool = False
    extra: dict[str, Any] = field(default_factory=dict)

    @property
    def width(self) -> int:
        return self.bounds.get("width", 0)

    @property
    def height(self) -> int:
        return self.bounds.get("height", 0)

    @property
    def is_interactive(self) -> bool:
        return self.visible and self.showing and self.enabled

    @classmethod
    def from_response(cls, element_id: str, data: dict) -> "ElementInfo":
        return cls(
            element_id=element_id,
            visible=data.get("visible", False),
            enabled=data.get("enabled", True),
            bounds=data.get("bounds", {}),
            showing=data.get("showing", False),
            focused=data.get("focused", False),
            extra=data,
        )


class HarnessConnectionError(Exception):
    """Raised when the test harness is unreachable."""


class HarnessCrashedError(Exception):
    """Raised when a previously connected harness stops responding (crash)."""


class HarnessQueryError(RuntimeError):
    """A state query the harness could not answer (timeout, missing track, error).

    Never read as an empty result: an empty list means the harness answered "none".
    """


class ElementNotFoundError(Exception):
    """Raised when a required element is not registered."""


class MultiScoperTestClient:
    """HTTP client for the MultiScoper test harness."""

    DEFAULT_URL = "http://localhost:8765"
    DEFAULT_TIMEOUT = 10.0

    def __init__(self, base_url: str = DEFAULT_URL):
        self.base_url = base_url
        self.timeout = self.DEFAULT_TIMEOUT
        self._was_connected = False

    # ── HTTP primitives ─────────────────────────────────────────────

    def _check_crash(self) -> None:
        """Raise immediately if harness was connected but is now unreachable."""
        if not self._was_connected:
            return
        try:
            r = requests.get(f"{self.base_url}/health", timeout=2.0)
            if r.status_code == 200:
                return
        except requests.exceptions.ConnectionError:
            pass
        raise HarnessCrashedError(
            "Test harness crashed — was connected but is no longer reachable. "
            "Check crash logs in ~/Library/Logs/DiagnosticReports/"
        )

    def _get(self, path: str, **kwargs) -> requests.Response:
        return requests.get(f"{self.base_url}{path}", timeout=self.timeout, **kwargs)

    def _post(
        self,
        path: str,
        payload: dict[str, Any] | None = None,
        *,
        timeout: float | None = None,
    ) -> requests.Response:
        return requests.post(
            f"{self.base_url}{path}",
            json=payload or {},
            timeout=timeout if timeout is not None else self.timeout,
        )

    def _get_json(self, path: str, **kwargs) -> dict[str, Any] | None:
        try:
            r = self._get(path, **kwargs)
        except requests.exceptions.ConnectionError:
            self._check_crash()
            return None
        self._was_connected = True
        if r.status_code == 200:
            return r.json()
        return None

    def _get_list(self, path: str) -> list[dict]:
        """GET a list the harness reports in `data`; raise HarnessQueryError when it cannot answer."""
        try:
            r = self._get(path)
        except requests.exceptions.ConnectionError as err:
            self._check_crash()
            raise HarnessQueryError(f"GET {path}: harness unreachable") from err
        self._was_connected = True
        try:
            body = r.json()
        except ValueError:
            body = {}
        data = body.get("data") if isinstance(body, dict) else None
        if r.status_code == 200 and isinstance(body, dict) and body.get("success") and isinstance(data, list):
            return data
        error = body.get("error") if isinstance(body, dict) else None
        raise HarnessQueryError(f"GET {path} failed (HTTP {r.status_code}): {error or r.text[:200]}")

    def _post_json(
        self,
        path: str,
        payload: dict[str, Any] | None = None,
        *,
        timeout: float | None = None,
    ) -> dict[str, Any] | None:
        try:
            r = self._post(path, payload, timeout=timeout)
        except requests.exceptions.ConnectionError:
            self._check_crash()
            return None
        self._was_connected = True
        if r.status_code == 200:
            return r.json()
        return None

    def _post_ok(self, path: str, payload: dict[str, Any] | None = None) -> bool:
        """POST and return True only if response has success=true."""
        resp = self._post_json(path, payload)
        return resp is not None and resp.get("success", False)

    # ── Connection ──────────────────────────────────────────────────

    def wait_for_harness(self, max_retries: int = 15, delay: float = 1.0) -> None:
        """Block until the harness /health endpoint responds. Raises on timeout."""
        for _ in range(max_retries):
            try:
                r = requests.get(f"{self.base_url}/health", timeout=2.0)
                if r.status_code == 200:
                    self._was_connected = True
                    return
            except requests.exceptions.ConnectionError:
                pass
            time.sleep(delay)
        raise HarnessConnectionError(f"Test harness unreachable at {self.base_url} after {max_retries} attempts")

    def health_check(self) -> dict:
        """Raw health check. Returns full response dict or raises on failure."""
        r = self._get("/health")
        if r.status_code != 200:
            raise RuntimeError(f"Health check failed with status {r.status_code}")
        return r.json()

    # ── Condition-based waits ───────────────────────────────────────

    def wait_until(self, predicate, *, timeout_s: float = 5.0, poll_s: float = 0.15, desc: str = "") -> bool:
        """
        Poll ``predicate()`` until it returns a truthy value or timeout expires.
        A HarnessQueryError from the predicate counts as "not yet" and is retried.
        Returns the truthy value on success; raises TimeoutError on failure.
        """
        deadline = time.monotonic() + timeout_s
        last_result = None
        while time.monotonic() < deadline:
            try:
                last_result = predicate()
            except HarnessQueryError as err:
                # The harness could not answer this time (busy message thread): ask again
                last_result = err
            else:
                if last_result:
                    return last_result
            time.sleep(poll_s)
        msg = desc or "Condition not met"
        raise TimeoutError(f"{msg} (waited {timeout_s}s, last={last_result})")

    def wait_for_element(self, element_id: str, timeout_s: float = 5.0) -> ElementInfo:
        """Wait for an element to be registered. Returns its ElementInfo."""

        def check():
            return self.get_element(element_id)

        return self.wait_until(check, timeout_s=timeout_s, desc=f"element '{element_id}' to exist")

    def wait_for_visible(self, element_id: str, timeout_s: float = 5.0) -> ElementInfo:
        """Wait for an element to be visible+showing."""

        def check():
            el = self.get_element(element_id)
            return el if (el and el.visible and el.showing) else None

        return self.wait_until(check, timeout_s=timeout_s, desc=f"element '{element_id}' to be visible")

    def wait_for_not_visible(self, element_id: str, timeout_s: float = 5.0) -> bool:
        """Wait for an element to disappear or become invisible."""

        def check():
            el = self.get_element(element_id)
            return el is None or not el.visible or not el.showing

        return self.wait_until(check, timeout_s=timeout_s, desc=f"element '{element_id}' to disappear")

    def wait_for_oscillator_count(self, expected: int, timeout_s: float = 5.0) -> list[dict]:
        """Wait until oscillator list reaches expected count."""

        def check():
            oscs = self.get_oscillators()
            if len(oscs) == expected:
                return oscs if oscs else True  # Avoid falsy [] for count==0
            return None

        result = self.wait_until(check, timeout_s=timeout_s, desc=f"oscillator count to be {expected}")
        return result if isinstance(result, list) else []

    # ── Editor lifecycle ────────────────────────────────────────────

    def open_editor(self, track_id: int = 0, wait_timeout_s: float = 10.0) -> None:
        """
        Open the plugin editor and block until UI elements are registered.
        Raises on failure.
        """
        try:
            r = self._post(f"/track/{track_id}/showEditor")
        except requests.exceptions.ConnectionError as err:
            self._check_crash()
            raise RuntimeError("Failed to open editor: harness unreachable") from err
        resp = r.json()
        if r.status_code != 200 or not resp.get("success"):
            raise RuntimeError(f"Failed to open editor: {resp.get('error', 'unknown')}")

        data = resp.get("data", {})
        if data.get("alreadyOpen") and data.get("elementsRegistered", 0) > 0:
            return

        # Poll for elements to appear. Assign the JSON response once per
        # poll iteration instead of fetching it twice (the previous
        # `lambda: _get_json(...) and _get_json(...)` pattern issued two
        # HTTP round-trips per check — wasted over the full e2e suite
        # since every test opens the editor).
        def elements_ready():
            resp = self._get_json("/ui/elements")
            return resp is not None and resp.get("data", {}).get("count", 0) > 0

        self.wait_until(
            elements_ready,
            timeout_s=wait_timeout_s,
            desc="editor UI elements to register",
        )

    def close_editor(self, track_id: int = 0) -> None:
        self._post(f"/track/{track_id}/hideEditor")

    def verify_editor_ready(self) -> int:
        """Return the number of registered UI elements, or 0 if not ready."""
        resp = self._get_json("/ui/elements")
        if resp:
            return resp.get("data", {}).get("count", 0)
        return 0

    # ── State management ────────────────────────────────────────────

    def reset_state(self) -> None:
        """Reset plugin to default state (remove all oscillators and panes)."""
        self._post_ok("/state/reset")

    def save_state(self, path: str) -> bool:
        return self._post_ok("/state/save", {"path": path})

    def load_state(self, path: str) -> bool:
        return self._post_ok("/state/load", {"path": path})

    # ── Element queries ─────────────────────────────────────────────

    def get_element(self, element_id: str) -> ElementInfo | None:
        """Query element info. Returns None if element not registered."""
        try:
            r = self._get(f"/ui/element/{element_id}")
        except requests.exceptions.ConnectionError:
            return None
        if r.status_code == 404:
            return None
        if r.status_code == 200:
            resp = r.json()
            if not resp.get("success"):
                return None
            return ElementInfo.from_response(element_id, resp.get("data", {}))
        return None

    def element_exists(self, element_id: str) -> bool:
        return self.get_element(element_id) is not None

    def element_visible(self, element_id: str) -> bool:
        el = self.get_element(element_id)
        return el is not None and el.visible and el.showing

    # ── UI interactions ─────────────────────────────────────────────

    def click(self, element_id: str) -> bool:
        return self._post_ok("/ui/click", {"elementId": element_id})

    def double_click(self, element_id: str) -> bool:
        return self._post_ok("/ui/doubleClick", {"elementId": element_id})

    def click_at_offset(self, element_id: str, offset_x: int, offset_y: int) -> bool:
        """Click at a specific pixel offset within an element.

        Use when an interactive region is sub-bounds — e.g. the swatch
        strip on an oscillator list item that opens the color dialog,
        distinct from the settings button trigger at a different offset.
        """
        return self._post_ok(
            "/ui/clickAtOffset",
            {"elementId": element_id, "offsetX": offset_x, "offsetY": offset_y},
        )

    def double_click_at_offset(self, element_id: str, offset_x: int, offset_y: int) -> bool:
        return self._post_ok(
            "/ui/doubleClickAtOffset",
            {"elementId": element_id, "offsetX": offset_x, "offsetY": offset_y},
        )

    def right_click(self, element_id: str) -> bool:
        return self._post_ok("/ui/rightClick", {"elementId": element_id})

    def hover(self, element_id: str, duration_ms: int = 500, offset: tuple[int, int] | None = None) -> bool:
        """Hover the element at its centre, or at offset (x, y) in its local pixels.

        Enter and move go to what a real pointer there is over (the deepest child
        that takes the mouse), and the pointer leaves after duration_ms.
        """
        payload: dict[str, Any] = {"elementId": element_id, "durationMs": duration_ms}
        if offset is not None:
            payload.update(offsetX=offset[0], offsetY=offset[1])
        return self._post_ok("/ui/hover", payload)

    def type_text(self, element_id: str, text: str) -> bool:
        return self._post_ok("/ui/typeText", {"elementId": element_id, "text": text})

    def clear_text(self, element_id: str) -> bool:
        return self._post_ok("/ui/clearText", {"elementId": element_id})

    def select_dropdown_item(self, element_id: str, item_id: str) -> bool:
        return self._post_ok("/ui/select", {"elementId": element_id, "itemId": item_id})

    def select_dropdown_index(self, element_id: str, index: int) -> bool:
        return self._post_ok("/ui/select", {"elementId": element_id, "itemId": index})

    def set_slider(self, element_id: str, value: float) -> bool:
        return self._post_ok("/ui/slider", {"elementId": element_id, "value": value})

    def increment_slider(self, element_id: str) -> dict | None:
        return self._post_json("/ui/slider/increment", {"elementId": element_id})

    def decrement_slider(self, element_id: str) -> dict | None:
        return self._post_json("/ui/slider/decrement", {"elementId": element_id})

    def reset_slider(self, element_id: str) -> dict | None:
        return self._post_json("/ui/slider/reset", {"elementId": element_id})

    def toggle(self, element_id: str, state: bool) -> bool:
        return self._post_ok("/ui/toggle", {"elementId": element_id, "value": state})

    def drag(self, from_id: str, to_id: str) -> bool:
        return self._post_ok("/ui/drag", {"from": from_id, "to": to_id})

    def drag_offset(self, element_id: str, dx: int, dy: int) -> bool:
        return self._post_ok("/ui/dragOffset", {"elementId": element_id, "deltaX": dx, "deltaY": dy})

    def scroll(self, element_id: str, delta_y: float, delta_x: float = 0.0) -> dict | None:
        resp = self._post_json("/ui/scroll", {"elementId": element_id, "deltaY": delta_y, "deltaX": delta_x})
        if resp and resp.get("success"):
            return resp.get("data", {})
        return None

    def key_press(self, key: str) -> bool:
        return self._post_ok("/ui/keyPress", {"key": key})

    # ── Oscillator state ────────────────────────────────────────────

    def get_oscillators(self) -> list[dict]:
        return self._get_list("/state/oscillators")

    def get_oscillator_by_id(self, osc_id: str) -> dict | None:
        for osc in self.get_oscillators():
            if osc.get("id") == osc_id:
                return osc
        return None

    def add_oscillator(
        self,
        source_id: str,
        *,
        name: str = "Test Oscillator",
        colour: str = "",
        pane_id: str = "",
        mode: str = "FullStereo",
    ) -> str | None:
        """Add oscillator via state API. Returns oscillator ID or None."""
        payload: dict[str, Any] = {"sourceId": source_id, "name": name, "mode": mode}
        if colour:
            payload["colour"] = colour
        if pane_id:
            payload["paneId"] = pane_id
        resp = self._post_json("/state/oscillator/add", payload)
        if resp and resp.get("success"):
            data = resp.get("data", {})
            return data.get("id")
        return None

    def update_oscillator(self, osc_id: str, **fields) -> bool:
        payload = {"id": osc_id, **fields}
        return self._post_ok("/state/oscillator/update", payload)

    def delete_oscillator(self, osc_id: str) -> bool:
        """Delete an oscillator by ID via state API."""
        return self._post_ok("/state/oscillator/delete", {"oscillatorId": osc_id})

    def delete_oscillator_on_track(self, osc_id: str, track_id: int) -> bool:
        """Delete an oscillator by ID on a specific track."""
        return self._post_ok(
            f"/state/oscillator/delete?trackId={track_id}",
            {"oscillatorId": osc_id, "trackId": track_id},
        )

    def reorder_oscillators(self, from_index: int, to_index: int) -> bool:
        return self._post_ok("/state/oscillator/reorder", {"fromIndex": from_index, "toIndex": to_index})

    def move_oscillator(self, osc_id: str, pane_id: str) -> bool:
        """Move an oscillator to a different pane."""
        return self._post_ok("/state/oscillator/move", {"id": osc_id, "paneId": pane_id})

    # ── Pane / Source state ─────────────────────────────────────────

    def get_panes(self) -> list[dict]:
        return self._get_list("/state/panes")

    def add_pane(self, name: str = "New Pane") -> str | None:
        """Add a new pane. Returns pane ID or None."""
        resp = self._post_json("/state/pane/add", {"name": name})
        if resp and resp.get("success"):
            return resp.get("data", {}).get("id")
        return None

    def remove_pane(self, pane_id: str) -> bool:
        """Remove a pane by ID."""
        return self._post_ok("/state/pane/remove", {"id": pane_id})

    def get_sources(self) -> list[dict]:
        return self._get_list("/state/sources")

    def get_first_source_id(self) -> str:
        """Return first source ID or raise if none available."""
        sources = self.get_sources()
        if not sources:
            raise RuntimeError("No audio sources available in test harness")
        return sources[0]["id"]

    # ── Transport control ───────────────────────────────────────────

    def transport_play(self) -> bool:
        return self._post_ok("/transport/play")

    def transport_stop(self) -> bool:
        return self._post_ok("/transport/stop")

    def set_bpm(self, bpm: float) -> bool:
        return self._post_ok("/transport/setBpm", {"bpm": bpm})

    def set_position(self, samples: int) -> bool:
        return self._post_ok("/transport/setPosition", {"samples": samples})

    def get_transport_state(self) -> dict | None:
        resp = self._get_json("/transport/state")
        if resp and resp.get("success"):
            return resp.get("data", {})
        return None

    def is_playing(self) -> bool:
        state = self.get_transport_state()
        return bool(state and state.get("playing"))

    def get_bpm(self) -> float:
        state = self.get_transport_state()
        return state.get("bpm", 120.0) if state else 120.0

    # ── Track audio control ─────────────────────────────────────────

    def set_track_audio(
        self,
        track_id: int,
        *,
        waveform: str = "sine",
        frequency: float = 440.0,
        amplitude: float = 0.8,
        stereo: str = "mono",
    ) -> bool:
        """Set the track's test tone. waveform: "sine", "square", "saw", "triangle",
        "noise", "silence" or "dc" (a constant level at amplitude); stereo: "mono"
        (R = L), "antiphase" (R = -L) or "leftonly" (R silent). An unknown name fails."""
        return self._post_ok(
            f"/track/{track_id}/audio",
            {"waveform": waveform, "frequency": frequency, "amplitude": amplitude, "stereo": stereo},
        )

    def get_track_info(self, track_id: int) -> dict | None:
        resp = self._get_json(f"/track/{track_id}/info")
        if resp and resp.get("success"):
            return resp.get("data", {})
        return None

    # ── Screenshots (last resort) ────────────────────────────────────

    def take_screenshot(self, path: str, element: str = "window") -> bool:
        return self._post_ok("/screenshot", {"path": path, "element": element})

    def capture_window(self, path: str, probe: dict[str, int] | None = None) -> dict[str, Any] | None:
        """Screenshot the editor window and optionally sample a region of it.

        `probe` is a rectangle {x, y, w, h} in editor coordinates; the response's
        "probe" holds its median {r, g, b} and, under "brightest", its brightest
        pixel. "method" is "nativeWindow" (includes
        OpenGL output) or "componentSnapshot" (software paint only).
        """
        payload: dict[str, Any] = {"path": path, "element": "window"}
        if probe is not None:
            payload["probe"] = probe
        resp = self._post_json("/screenshot", payload)
        if resp and resp.get("success"):
            return resp.get("data", {})
        return None

    # ── Waveform state ─────────────────────────────────────────────

    def get_waveform_state(self) -> dict | None:
        """Get full waveform render state including per-pane waveform info."""
        resp = self._get_json("/waveform/state")
        if resp:
            return resp.get("data", resp)
        return None

    def get_waveform_for_pane(self, pane_index: int = 0) -> list[dict]:
        """Get waveform info for a specific pane. Returns list of waveform dicts."""
        state = self.get_waveform_state()
        if state and "panes" in state and len(state["panes"]) > pane_index:
            return state["panes"][pane_index].get("waveforms", [])
        return []

    def get_display_samples(self, pane_index: int = 0) -> int:
        """Get displaySamples from the first waveform in the given pane,
        falling back to the top-level value if no panes/waveforms exist."""
        state = self.get_waveform_state()
        if not state:
            return 0
        waveforms = self.get_waveform_for_pane(pane_index)
        if waveforms:
            return waveforms[0].get("displaySamples", 0)
        # Fall back to top-level displaySamples (from timing engine directly)
        return state.get("displaySamples", 0)

    def wait_for_waveform_data(self, pane_index: int = 0, timeout_s: float = 5.0) -> list[dict]:
        """Wait until at least one waveform in the pane has data."""

        def check():
            wfs = self.get_waveform_for_pane(pane_index)
            return wfs if wfs and any(w.get("hasWaveformData") for w in wfs) else None

        return self.wait_until(check, timeout_s=timeout_s, desc="waveform data to be available")

    # ── Metrics ─────────────────────────────────────────────────────

    def metrics_start(self, interval_ms: int = 50) -> bool:
        return self._post_ok("/metrics/start", {"intervalMs": interval_ms})

    def metrics_stop(self) -> bool:
        return self._post_ok("/metrics/stop")

    def metrics_reset(self) -> bool:
        return self._post_ok("/metrics/reset")

    def metrics_current(self) -> dict | None:
        resp = self._get_json("/metrics/current")
        if resp and resp.get("success"):
            return resp.get("data", {})
        return None

    def metrics_stats(self) -> dict | None:
        resp = self._get_json("/metrics/stats")
        if resp and resp.get("success"):
            return resp.get("data", {})
        return None

    # ── Focus / keyboard navigation ────────────────────────────────

    def focus(self, element_id: str) -> bool:
        return self._post_ok("/ui/focus", {"elementId": element_id})

    def get_focused(self) -> dict | None:
        resp = self._get_json("/ui/focused")
        if resp and resp.get("success"):
            return resp.get("data", {})
        return None

    def focus_next(self) -> bool:
        return self._post_ok("/ui/focusNext")

    def focus_previous(self) -> bool:
        return self._post_ok("/ui/focusPrevious")

    # ── Diagnostic ─────────────────────────────────────────────────

    def get_diagnostic_snapshot(self) -> dict | None:
        """Fetch the full diagnostic snapshot (all state in one call)."""
        resp = self._get_json("/diagnostic/snapshot")
        if resp and resp.get("success"):
            return resp.get("data", {})
        return None

    def wait_for_new_audio(self, samples: int | None = None, timeout_s: float = 5.0) -> None:
        """Let the transport play `samples` more samples (default: one display window), so what is
        measured or on screen holds only audio set before this call. Counts processed samples, not
        wall time, so it holds on a loaded machine. The transport must be playing."""
        snapshot = self.get_diagnostic_snapshot()
        assert snapshot is not None, "diagnostic snapshot unavailable"
        start = snapshot["transport"]["positionSamples"]
        if samples is None:
            samples = round(snapshot["timing"]["actualIntervalMs"] / 1000.0 * snapshot["daw"]["sampleRate"])

        def played() -> float:
            now = self.get_diagnostic_snapshot() or {}
            return now.get("transport", {}).get("positionSamples", start) - start

        self.wait_until(lambda: played() > samples, timeout_s=timeout_s, desc=f"{samples} samples of new audio")

    def get_juce_assertions(self, after: int | None = None) -> dict | None:
        """Failed JUCE assertions recorded by the harness.

        Returns {"count": total so far, "assertions": [{"sequence", "message"}]};
        the list holds the assertions numbered above `after` and is empty
        when `after` is None.
        """
        params = {} if after is None else {"after": after}
        resp = self._get_json("/diagnostic/assertions", params=params)
        if resp and resp.get("success"):
            return resp.get("data", {})
        return None

    def trigger_juce_assertion(self) -> bool:
        """Make the harness fail a jassert on purpose (tests of the assertion guard)."""
        return self._post_ok("/diagnostic/assertions/trigger")

    def get_displayed_waveform(self, pane_index: int = 0, waveform_index: int = 0) -> dict | None:
        """State of a waveform as the open editor displays it (gainLinear,
        autoScale, mode, displayedPeaks, editorBounds, ...), or None while
        that waveform does not exist."""
        snapshot = self.get_diagnostic_snapshot() or {}
        panes = snapshot.get("gui", {}).get("panes", [])
        if pane_index >= len(panes):
            return None
        waveforms = panes[pane_index].get("waveforms", [])
        if waveform_index >= len(waveforms):
            return None
        return waveforms[waveform_index]

    def get_displayed_peaks(self, pane_index: int = 0, waveform_index: int = 0) -> dict | None:
        """Peaks of what a waveform displays after its processing mode:
        {"mode", "primary", "secondary"} (secondary None for single-channel
        modes), or None while that waveform does not exist."""
        wf = self.get_displayed_waveform(pane_index, waveform_index)
        return None if wf is None else {"mode": wf["mode"], **wf["displayedPeaks"]}

    def get_registered_element_ids(self) -> list[str]:
        """Return all currently registered element IDs."""
        resp = self._get_json("/ui/elements")
        if resp and resp.get("success"):
            data = resp.get("data", {})
            elements = data.get("elements", [])
            return [e["testId"] for e in elements if "testId" in e]
        return []

    # ── Layout / column management ─────────────────────────────────

    def get_layout_info(self) -> dict | None:
        """Get current column layout info (columns, paneCount, editor size)."""
        resp = self._get_json("/layout")
        if resp and resp.get("success"):
            return resp.get("data", {})
        return None

    def set_column_layout(self, columns: int) -> bool:
        """Set column layout (1, 2, or 3). Returns True on success."""
        resp = self._post_json("/layout", {"columns": columns})
        if resp and resp.get("success"):
            return resp.get("data", {}).get("status") == "ok"
        return False

    def get_pane_layout(self) -> dict | None:
        """Get per-pane bounds and column indices.

        Returns dict with:
          columns: int
          availableArea: {x, y, width, height}
          panes: [{index, id, name, columnIndex, bounds: {x, y, width, height}}, ...]
        """
        resp = self._get_json("/panes")
        if resp and resp.get("success"):
            return resp.get("data", {})
        return None

    def move_pane_position(self, from_index: int, to_index: int) -> bool:
        """Move a pane from one position to another. Returns True on success."""
        resp = self._post_json("/pane/move", {"fromIndex": from_index, "toIndex": to_index})
        if resp and resp.get("success"):
            return resp.get("data", {}).get("status") == "ok"
        return False

    # ── Multi-instance / Track lifecycle ──────────────────────────

    def get_tracks(self) -> list[dict]:
        """Get all tracks with indices, names, sourceIds, and editor state."""
        return self._get_list("/daw/tracks")

    def add_track(self, name: str = "") -> dict | None:
        """Add a new track at runtime. Returns {trackIndex, sourceId, name}."""
        resp = self._post_json("/daw/track/add", {"name": name})
        if resp and resp.get("success"):
            return resp.get("data", {})
        return None

    def remove_track(self, track_index: int) -> bool:
        """Remove a track at runtime."""
        return self._post_ok("/daw/track/remove", {"trackIndex": track_index})

    # ── Track-scoped state ───────────────────────────────────────

    def get_oscillators_for_track(self, track_id: int) -> list[dict]:
        """Get oscillators for a specific track's plugin instance."""
        return self._get_list(f"/state/oscillators?trackId={track_id}")

    def add_oscillator_to_track(
        self,
        track_id: int,
        source_id: str,
        *,
        name: str = "Test Oscillator",
        colour: str = "",
        mode: str = "FullStereo",
    ) -> str | None:
        """Add oscillator to a specific track's plugin instance."""
        payload: dict[str, Any] = {
            "sourceId": source_id,
            "name": name,
            "mode": mode,
            "trackId": track_id,
        }
        if colour:
            payload["colour"] = colour
        resp = self._post_json(f"/state/oscillator/add?trackId={track_id}", payload)
        if resp and resp.get("success"):
            return resp.get("data", {}).get("id")
        return None

    def reset_track_state(self, track_id: int) -> bool:
        """Reset state for a specific track's plugin instance."""
        return self._post_ok(f"/state/reset?trackId={track_id}", {"trackId": track_id})

    def get_panes_for_track(self, track_id: int) -> list[dict]:
        """Get panes for a specific track's plugin instance."""
        return self._get_list(f"/state/panes?trackId={track_id}")

    def get_waveform_state_for_track(self, track_id: int) -> dict | None:
        """Get waveform state for a specific track's plugin instance."""
        resp = self._get_json(f"/waveform/state?trackId={track_id}")
        if resp:
            return resp.get("data", resp)
        return None

    # ── Track-scoped UI interaction ──────────────────────────────

    def click_on_track(self, element_id: str, track_id: int) -> bool:
        """Click an element scoped to a specific track's editor."""
        return self._post_ok(
            f"/ui/click?trackId={track_id}",
            {"elementId": element_id, "trackId": track_id},
        )

    def get_element_for_track(self, element_id: str, track_id: int) -> ElementInfo | None:
        """Get element info scoped to a specific track's editor."""
        try:
            r = self._get(f"/ui/element/{element_id}?trackId={track_id}")
        except requests.exceptions.ConnectionError:
            return None
        if r.status_code == 200:
            resp = r.json()
            if resp.get("success"):
                return ElementInfo.from_response(element_id, resp.get("data", {}))
        return None

    def element_exists_on_track(self, element_id: str, track_id: int) -> bool:
        """Check if an element exists in a specific track's editor."""
        return self.get_element_for_track(element_id, track_id) is not None

    # ── Cross-instance queries ───────────────────────────────────

    def get_source_for_track(self, track_id: int) -> str | None:
        """Get the source ID registered by a specific track."""
        info = self.get_track_info(track_id)
        if info:
            return info.get("sourceId")
        return None

    def wait_for_source_count(self, expected: int, timeout_s: float = 5.0) -> list[dict]:
        """Wait until the global source count reaches expected."""

        def check():
            sources = self.get_sources()
            return sources if len(sources) == expected else None

        return self.wait_until(
            check,
            timeout_s=timeout_s,
            desc=f"source count to be {expected}",
        )


def displayed_peaks_match(
    peaks: dict | None, mode: str, primary: float, secondary: float | None, tolerance: float = 0.06
) -> bool:
    """True when get_displayed_peaks() shows `mode` with these peaks; secondary
    None means a single-channel display. The default tolerance covers the capture
    decimation filter's ripple on a full-scale tone."""
    if peaks is None or peaks["mode"] != mode or abs(peaks["primary"] - primary) > tolerance:
        return False
    if secondary is None:
        return peaks["secondary"] is None
    return peaks["secondary"] is not None and abs(peaks["secondary"] - secondary) <= tolerance
