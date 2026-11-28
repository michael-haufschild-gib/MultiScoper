#!/usr/bin/env python3
"""
MultiScoper Scenario-Based E2E Test Runner

Reads YAML scenario definitions and executes them against the test harness.
Produces structured diagnostic reports with full state snapshots on failure.

Usage:
    python scenario_runner.py                    # Run all scenarios
    python scenario_runner.py --scenario core    # Run scenarios/core.yaml only
    python scenario_runner.py --json             # Output JSON report
    python scenario_runner.py --dry-run          # Parse and validate only

Designed for AI coding agent consumption: one command, complete diagnostic output.
"""

import argparse
import contextlib
import json as json_module
import math
import operator
import sys
import time
from collections.abc import Callable
from pathlib import Path
from typing import Any

from multiscoper_test_utils import HarnessConnectionError, MultiScoperTestClient

try:
    import yaml
except ImportError:
    yaml = None

SCENARIOS_DIR = Path(__file__).parent / "scenarios"
URL = "http://localhost:8765"
WAIT_FOR_TIMEOUT_S = 5.0
WAIT_FOR_POLL_S = 0.15
SILENCE_PEAK = 0.05


# ── Assertion Evaluators ────────────────────────────────────────────────────

Result = dict[str, Any]
Check = Callable[[dict, dict, Result], None]


def _resolve_path(snapshot: dict, path: str) -> Any:
    """Resolve a dotted path like 'oscillators[0].captureBuffer.peak' in snapshot."""
    current = snapshot
    for part in path.replace("[", ".[").split("."):
        if not part:
            continue
        if part.startswith("[") and part.endswith("]"):
            idx = int(part[1:-1])
            if isinstance(current, list) and 0 <= idx < len(current):
                current = current[idx]
            else:
                return None
        elif isinstance(current, dict):
            current = current.get(part)
        else:
            return None
        if current is None:
            return None
    return current


def _oscillator(assertion: dict, snapshot: dict, result: Result) -> dict | None:
    """The oscillator an assertion names (index 0 by default), or None with the reason in result."""
    oscs = snapshot.get("oscillators", [])
    idx = assertion.get("oscillator", 0)
    if idx < len(oscs):
        return oscs[idx]
    result.update(detail=f"oscillator index {idx} out of range (have {len(oscs)})")
    return None


def _label(assertion: dict, osc: dict) -> str:
    return f"osc[{assertion.get('oscillator', 0)}] '{osc.get('name', '')}'"


def _count_of(key: str) -> Check:
    def check(assertion: dict, snapshot: dict, result: Result) -> None:
        expected = assertion.get("expected", 0)
        actual = len(snapshot.get(key, []))
        result.update(passed=actual == expected, expected=expected, actual=actual)

    return check


def _waveform_has_data(assertion: dict, snapshot: dict, result: Result) -> None:
    osc = _oscillator(assertion, snapshot, result)
    if osc is not None:
        has = osc.get("captureBuffer", {}).get("hasData", False)
        result.update(passed=has, expected=True, actual=has, detail=_label(assertion, osc))


def _peak(above: bool, default_threshold: float) -> Check:
    def check(assertion: dict, snapshot: dict, result: Result) -> None:
        osc = _oscillator(assertion, snapshot, result)
        if osc is None:
            return
        threshold = assertion.get("threshold", default_threshold)
        peak = osc.get("captureBuffer", {}).get("peak", 0.0)
        result.update(
            passed=peak > threshold if above else peak < threshold,
            expected=f"{'>' if above else '<'} {threshold}",
            actual=round(peak, 4),
            detail=_label(assertion, osc),
        )

    return check


def _display_samples(fixed_threshold: float | None) -> Check:
    def check(assertion: dict, snapshot: dict, result: Result) -> None:
        threshold = assertion.get("threshold", 0) if fixed_threshold is None else fixed_threshold
        ds = snapshot.get("timing", {}).get("displaySamples", 0)
        result.update(passed=ds > threshold, expected=f"> {threshold}", actual=ds)

    return check


def _transport(playing: bool) -> Check:
    def check(_assertion: dict, snapshot: dict, result: Result) -> None:
        actual = snapshot.get("transport", {}).get("playing", False)
        result.update(passed=actual == playing, expected=playing, actual=actual)

    return check


def _timing_mode(assertion: dict, snapshot: dict, result: Result) -> None:
    expected = assertion.get("expected", "TIME")
    actual = snapshot.get("timing", {}).get("mode", "")
    result.update(passed=actual == expected, expected=expected, actual=actual)


def _visibility(visible: bool) -> Check:
    def check(assertion: dict, snapshot: dict, result: Result) -> None:
        osc = _oscillator(assertion, snapshot, result)
        if osc is not None:
            # A missing field fails both checks.
            actual = osc.get("visible", not visible)
            result.update(passed=actual == visible, expected=visible, actual=actual)

    return check


def _all_waveforms_have_data(_assertion: dict, snapshot: dict, result: Result) -> None:
    oscs = snapshot.get("oscillators", [])
    missing = [o["name"] for o in oscs if not o.get("captureBuffer", {}).get("hasData", False)]
    result.update(passed=not missing, expected="all have data", actual=f"missing: {missing}" if missing else "all OK")


def _all_peaks_above(assertion: dict, snapshot: dict, result: Result) -> None:
    threshold = assertion.get("threshold", 0.1)
    peaks = [o.get("captureBuffer", {}).get("peak", 0) for o in snapshot.get("oscillators", [])]
    result.update(
        passed=all(p > threshold for p in peaks),
        expected=f"all > {threshold}",
        actual=[round(p, 4) for p in peaks],
    )


def _ordered(compare: Callable[[Any, Any], bool]) -> Callable[[Any, Any], bool]:
    """An ordering comparison that fails (rather than raising) when the field is absent."""
    return lambda actual, expected: actual is not None and compare(actual, expected)


def _same_value(actual: Any, expected: Any) -> bool:
    """Equality, with float fields compared at single precision: the plugin stores them
    as 32-bit floats, so a saved 0.3 reads back as 0.30000001192092896."""
    numbers = (int, float)
    if (
        isinstance(actual, numbers)
        and isinstance(expected, numbers)
        and not isinstance(actual, bool)
        and not isinstance(expected, bool)
        and (isinstance(actual, float) or isinstance(expected, float))
    ):
        return math.isclose(actual, expected, rel_tol=1e-6, abs_tol=1e-9)
    return actual == expected


FIELD_OPS: dict[str, Callable[[Any, Any], bool]] = {
    "==": _same_value,
    "!=": lambda actual, expected: not _same_value(actual, expected),
    ">": _ordered(operator.gt),
    "<": _ordered(operator.lt),
    ">=": _ordered(operator.ge),
    "<=": _ordered(operator.le),
    "contains": lambda actual, expected: expected in (actual or ""),
}


def _snapshot_field(assertion: dict, snapshot: dict, result: Result) -> None:
    """Generic: compare any snapshot field, addressed by dotted path, with a value."""
    path = assertion.get("path", "")
    op = assertion.get("op", "==")
    expected = assertion.get("value")
    actual = _resolve_path(snapshot, path)
    compare = FIELD_OPS.get(op)
    if compare is None:
        result.update(detail=f"unknown op '{op}' (known: {', '.join(FIELD_OPS)})")
    passed = compare is not None and compare(actual, expected)
    result.update(passed=passed, expected=f"{path} {op} {expected}", actual=actual)


CHECKS: dict[str, Check] = {
    "oscillator_count": _count_of("oscillators"),
    "pane_count": _count_of("panes"),
    "waveform_has_data": _waveform_has_data,
    "peak_above": _peak(above=True, default_threshold=0.1),
    "peak_below": _peak(above=False, default_threshold=0.05),
    "display_samples_positive": _display_samples(fixed_threshold=0),
    "display_samples_above": _display_samples(fixed_threshold=None),
    "transport_playing": _transport(playing=True),
    "transport_stopped": _transport(playing=False),
    "timing_mode": _timing_mode,
    "oscillator_visible": _visibility(visible=True),
    "oscillator_hidden": _visibility(visible=False),
    "all_waveforms_have_data": _all_waveforms_have_data,
    "all_peaks_above": _all_peaks_above,
    "snapshot_field": _snapshot_field,
}


def evaluate_assertion(assertion: dict, snapshot: dict) -> Result:
    """Evaluate a single assertion against the diagnostic snapshot.
    Returns {passed, check, expected, actual, detail}."""
    check = assertion.get("check", "")
    result: Result = {"check": check, "passed": False, "expected": "", "actual": "", "detail": ""}
    evaluator = CHECKS.get(check)
    if evaluator is None:
        result.update(detail=f"Unknown assertion type: {check}")
    else:
        evaluator(assertion, snapshot, result)
    return result


# ── Scenario Executor ───────────────────────────────────────────────────────


def _resolve_source(client: MultiScoperTestClient, source: str) -> str:
    """'auto' means track 0's own source: the track whose test tone setup.audio and the
    set_track_audio action control (the harness runs several tracks, all playing)."""
    if source != "auto":
        return source
    info = client.get_track_info(0)
    if not info or not info.get("sourceId"):
        raise RuntimeError("track 0 has no source to bind an 'auto' oscillator to")
    return info["sourceId"]


def _wait_for_no_oscillators(client: MultiScoperTestClient, desc: str) -> None:
    client.wait_until(lambda: len(client.get_oscillators()) == 0, timeout_s=3.0, desc=desc)


def _reset_and_open(client: MultiScoperTestClient, setup: dict) -> None:
    reset = setup.get("reset", True)
    if reset:
        client.reset_state()
        _wait_for_no_oscillators(client, "reset")
    if not setup.get("open_editor", True):
        return
    client.open_editor()
    # The plugin auto-creates a default oscillator when the editor opens
    # with empty state. Clear it so scenarios start from a known blank slate.
    auto_oscs = client.get_oscillators()
    if auto_oscs and reset:
        for osc in auto_oscs:
            client.delete_oscillator(osc["id"])
        _wait_for_no_oscillators(client, "clear auto-created oscillators")


def _apply_transport_and_audio(client: MultiScoperTestClient, setup: dict) -> None:
    # The harness starts (and resets) with the transport playing, as a host in playback.
    transport = setup.get("transport")
    if transport == "playing":
        client.transport_play()
        client.wait_until(client.is_playing, timeout_s=2.0, desc="transport play")
    elif transport == "stopped":
        client.transport_stop()
        client.wait_until(lambda: not client.is_playing(), timeout_s=2.0, desc="transport stop")
    elif transport is not None:
        raise ValueError(f"setup.transport must be 'playing' or 'stopped', got {transport!r}")
    if "bpm" in setup:
        client.set_bpm(setup["bpm"])
    audio = setup.get("audio", {})
    if audio:
        client.set_track_audio(
            0,
            waveform=audio.get("waveform", "sine"),
            frequency=audio.get("frequency", 440.0),
            amplitude=audio.get("amplitude", 0.8),
        )


def _add_oscillators(client: MultiScoperTestClient, osc_defs: list) -> None:
    for i, osc_def in enumerate(osc_defs):
        osc_id = client.add_oscillator(
            _resolve_source(client, osc_def.get("source", "auto")),
            name=osc_def.get("name", f"Osc {i + 1}"),
            colour=osc_def.get("color", ""),
            mode=osc_def.get("mode", "FullStereo"),
        )
        if osc_id is None:
            raise RuntimeError(f"Failed to add oscillator {i}")
    if osc_defs:
        client.wait_for_oscillator_count(len(osc_defs), timeout_s=5.0)


def _apply_timing(client: MultiScoperTestClient, setup: dict) -> None:
    if "timing_mode" in setup:
        mode_seg = f"sidebar_timing_modeToggle_{setup['timing_mode'].lower()}"
        if client.element_exists("sidebar_timing"):
            client.click("sidebar_timing")
        if not client.click(mode_seg):
            raise RuntimeError(f"setup timing_mode: could not click {mode_seg}")
    if "interval_ms" in setup and not client.set_slider("sidebar_timing_intervalField", setup["interval_ms"]):
        raise RuntimeError("setup interval_ms: could not set sidebar_timing_intervalField")


def _peak_silent(client: MultiScoperTestClient) -> bool:
    wfs = client.get_waveform_for_pane(0)
    return bool(wfs) and wfs[0].get("peakLevel", 1.0) < SILENCE_PEAK


def _wait_for_setup(client: MultiScoperTestClient, setup: dict) -> None:
    """Wait for the state setup.wait_for names; a setup that never reaches it fails the scenario."""
    wait_for = setup.get("wait_for", "")
    if wait_for == "waveform_data":
        client.wait_for_waveform_data(pane_index=0, timeout_s=WAIT_FOR_TIMEOUT_S)
    elif wait_for == "settle":
        expected_osc = len(setup.get("oscillators", []))
        if expected_osc > 0:
            client.wait_for_oscillator_count(expected_osc, timeout_s=WAIT_FOR_TIMEOUT_S)
        if setup.get("transport") == "playing":
            client.wait_until(client.is_playing, timeout_s=WAIT_FOR_TIMEOUT_S, desc="transport")
    elif wait_for == "silence":
        client.wait_until(lambda: _peak_silent(client), timeout_s=WAIT_FOR_TIMEOUT_S, desc="silence")
    elif wait_for:
        raise ValueError(f"setup.wait_for must be waveform_data, settle or silence, got {wait_for!r}")


def execute_setup(client: MultiScoperTestClient, setup: dict):
    """Execute scenario setup steps."""
    _reset_and_open(client, setup)
    _apply_transport_and_audio(client, setup)
    _add_oscillators(client, setup.get("oscillators", []))
    _apply_timing(client, setup)
    _wait_for_setup(client, setup)


def get_snapshot(client: MultiScoperTestClient) -> dict:
    """Fetch the diagnostic snapshot."""
    resp = client._get_json("/diagnostic/snapshot")
    if resp and resp.get("success"):
        return resp.get("data", {})
    return {}


def _oscillator_id_at(client: MultiScoperTestClient, index: int) -> str:
    oscs = client.get_oscillators()
    if index >= len(oscs):
        raise RuntimeError(f"no oscillator at index {index} (have {len(oscs)})")
    return oscs[index]["id"]


def _must(outcome: object, what: str) -> None:
    """A harness call the scenario builds on: one the harness refused ends the scenario there."""
    if outcome is False or outcome is None:
        raise RuntimeError(f"{what} failed")


def _act_update_oscillator(client: MultiScoperTestClient, params: dict) -> None:
    params = dict(params)  # copy to avoid mutating the YAML
    _must(client.update_oscillator(_oscillator_id_at(client, params.pop("index", 0)), **params), "update_oscillator")


def _act_delete_oscillator(client: MultiScoperTestClient, params: dict) -> None:
    deleted_id = _oscillator_id_at(client, params.get("index", 0))
    _must(client.delete_oscillator(deleted_id), "delete_oscillator")
    # The state API confirms removal before the async UI refresh runs.
    client.wait_until(
        lambda: client.get_oscillator_by_id(deleted_id) is None,
        timeout_s=2.0,
        desc="oscillator deletion to propagate",
    )


def _act_add_oscillator(client: MultiScoperTestClient, params: dict) -> None:
    added = client.add_oscillator(
        _resolve_source(client, params.get("source", "auto")),
        name=params.get("name", "Step Osc"),
        colour=params.get("color", ""),
        mode=params.get("mode", "FullStereo"),
    )
    _must(added, "add_oscillator")


def _act_set_track_audio(client: MultiScoperTestClient, params: dict) -> None:
    set_audio = client.set_track_audio(
        params.get("track", 0),
        waveform=params.get("waveform", "sine"),
        frequency=params.get("frequency", 440.0),
        amplitude=params.get("amplitude", 0.8),
    )
    _must(set_audio, "set_track_audio")


def _act_transport_play(client: MultiScoperTestClient, _params: Any) -> None:
    client.transport_play()
    client.wait_until(client.is_playing, timeout_s=2.0, desc="transport play")


def _act_transport_stop(client: MultiScoperTestClient, _params: Any) -> None:
    client.transport_stop()
    client.wait_until(lambda: not client.is_playing(), timeout_s=2.0, desc="transport stop")


def _act_reset_state(client: MultiScoperTestClient, _params: Any) -> None:
    client.reset_state()
    _wait_for_no_oscillators(client, "state reset to complete")


def _act_move_oscillator(client: MultiScoperTestClient, params: dict) -> None:
    panes = client.get_panes()
    pane_idx = params.get("to_pane", 0)
    if pane_idx >= len(panes):
        raise RuntimeError(f"no pane at index {pane_idx} (have {len(panes)})")
    _must(
        client.move_oscillator(_oscillator_id_at(client, params.get("oscillator", 0)), panes[pane_idx]["id"]),
        "move_oscillator",
    )


def _act_wait_for_waveform(client: MultiScoperTestClient, _params: Any) -> None:
    client.wait_for_waveform_data(pane_index=0, timeout_s=WAIT_FOR_TIMEOUT_S)


# Actions map directly to HTTP API calls. open_editor deliberately keeps any
# auto-created oscillators: steps may expect them to survive close/open.
ACTIONS: dict[str, Callable[[MultiScoperTestClient, Any], None]] = {
    "update_oscillator": _act_update_oscillator,
    "delete_oscillator": _act_delete_oscillator,
    "add_oscillator": _act_add_oscillator,
    "set_track_audio": _act_set_track_audio,
    "transport_play": _act_transport_play,
    "transport_stop": _act_transport_stop,
    "set_bpm": lambda client, bpm: _must(client.set_bpm(bpm), f"set_bpm {bpm}"),
    "click": lambda client, element: _must(client.click(element), f"click {element}"),
    "toggle": lambda client, p: _must(client.toggle(p["element"], p["state"]), f"toggle {p['element']}"),
    "set_slider": lambda client, p: _must(client.set_slider(p["element"], p["value"]), f"set_slider {p['element']}"),
    "select_dropdown": lambda client, p: _must(
        client.select_dropdown_item(p["element"], p["item"]), f"select_dropdown {p['element']}"
    ),
    "open_editor": lambda client, _p: client.open_editor(),
    "close_editor": lambda client, _p: client.close_editor(),
    "reset_state": _act_reset_state,
    "save_state": lambda client, path: _must(client.save_state(path), f"save_state {path}"),
    "load_state": lambda client, path: _must(client.load_state(path), f"load_state {path}"),
    "add_pane": lambda client, p: _must(client.add_pane(p.get("name", "New Pane")), "add_pane"),
    "move_oscillator": _act_move_oscillator,
    "wait_for_waveform": _act_wait_for_waveform,
}


def execute_action(client: MultiScoperTestClient, action: dict):
    """Execute a single action step: a one-key mapping of action name to its parameters."""
    for name, params in action.items():
        handler = ACTIONS.get(name)
        if handler is None:
            raise ValueError(f"unknown action '{name}'")
        handler(client, params)


def _as_list(checks: dict | list) -> list:
    return [checks] if isinstance(checks, dict) else checks


def _outcomes(client: MultiScoperTestClient, checks: list) -> tuple[dict, list[Result]]:
    snapshot = get_snapshot(client)
    return snapshot, [evaluate_assertion(c, snapshot) for c in checks]


def _failing(outcomes: list[Result]) -> str:
    return "; ".join(
        f"{o['check']}: expected {o['expected']}, got {o['actual']} {o['detail']}".strip()
        for o in outcomes
        if not o["passed"]
    )


def _poll_until_checks_pass(client: MultiScoperTestClient, checks: list) -> tuple[dict, list[Result]]:
    """Poll fresh snapshots until every check passes or WAIT_FOR_TIMEOUT_S runs out; the last evaluation."""
    deadline = time.monotonic() + WAIT_FOR_TIMEOUT_S
    snapshot, outcomes = _outcomes(client, checks)
    while not all(o["passed"] for o in outcomes) and time.monotonic() < deadline:
        time.sleep(WAIT_FOR_POLL_S)
        snapshot, outcomes = _outcomes(client, checks)
    return snapshot, outcomes


def _wait_until_checks_pass(client: MultiScoperTestClient, checks: list) -> None:
    """An action's wait_for: the state the next steps build on. Never reaching it ends the scenario."""
    _, outcomes = _poll_until_checks_pass(client, checks)
    if not all(o["passed"] for o in outcomes):
        raise TimeoutError(f"wait_for not reached in {WAIT_FOR_TIMEOUT_S}s: {_failing(outcomes)}")


def _duration_s(value: Any) -> float:
    """'500ms', '1.5s' or a number of milliseconds."""
    if isinstance(value, str) and value.endswith("ms"):
        return int(value[:-2]) / 1000.0
    if isinstance(value, str) and value.endswith("s"):
        return float(value[:-1])
    if isinstance(value, (int, float)):
        return value / 1000.0
    raise ValueError(f"unrecognised duration {value!r}")


def _check_snapshot(client: MultiScoperTestClient, step: dict, result: Result) -> bool:
    """A check step: its checks pass once the state settles (polled, never a fixed sleep). With
    hold_for they must then keep passing that long, for what must not happen after an action."""
    checks = _as_list(step["check"])
    snapshot, outcomes = _poll_until_checks_pass(client, checks)
    if "hold_for" in step and all(o["passed"] for o in outcomes):
        until = time.monotonic() + _duration_s(step["hold_for"])
        while all(o["passed"] for o in outcomes) and time.monotonic() < until:
            time.sleep(WAIT_FOR_POLL_S)
            snapshot, outcomes = _outcomes(client, checks)
    result["snapshot"] = snapshot  # keep the latest
    result["assertions"].extend(outcomes)
    return all(o["passed"] for o in outcomes)


def _run_steps(client: MultiScoperTestClient, steps: list, result: Result) -> bool:
    all_passed = True
    for step in steps:
        if "action" in step:
            execute_action(client, step["action"])
            if "wait_for" in step:
                _wait_until_checks_pass(client, _as_list(step["wait_for"]))
        elif "check" in step:
            all_passed = _check_snapshot(client, step, result) and all_passed
        else:
            raise ValueError(f"a step is an action or a check, got {sorted(step)}")
    return all_passed


def run_scenario(client: MultiScoperTestClient, scenario: dict) -> dict:
    """Run a single scenario. Returns structured result.

    Supports two formats:
    1. Simple: setup → assertions (snapshot taken once after setup)
    2. Stepped: setup → steps[] where each step is action/check/wait
    """
    result: Result = {
        "name": scenario.get("name", "unnamed"),
        "passed": False,
        "assertions": [],
        "snapshot": None,
        "error": None,
    }
    try:
        execute_setup(client, scenario.get("setup", {}))
        steps = scenario.get("steps")
        if steps:
            result["passed"] = _run_steps(client, steps, result)
        else:
            result["passed"] = _check_snapshot(client, {"check": scenario.get("assertions", [])}, result)
    except Exception as e:
        result["error"] = str(e)
        with contextlib.suppress(Exception):
            result["snapshot"] = get_snapshot(client)

    # Cleanup: a harness that died mid-scenario is already reported as the error above.
    with contextlib.suppress(Exception):
        client.transport_stop()
        client.close_editor()
    for step in scenario.get("steps") or []:
        if saved := step.get("action", {}).get("save_state"):
            Path(saved).unlink(missing_ok=True)

    return result


# ── Report Formatting ───────────────────────────────────────────────────────


def format_snapshot_summary(snapshot: dict) -> str:
    """Format a concise snapshot summary for terminal output."""
    if not snapshot:
        return "    (no snapshot available)"
    lines = []
    oscs = snapshot.get("oscillators", [])
    for i, o in enumerate(oscs):
        cb = o.get("captureBuffer", {})
        lines.append(
            f"    osc[{i}] {o.get('name', '?')}: src={o.get('sourceId', '?')} "
            f"visible={o.get('visible')} peak={cb.get('peak', 0):.4f} "
            f"available={cb.get('available', 0)} hasData={cb.get('hasData')}"
        )
    t = snapshot.get("transport", {})
    lines.append(f"    transport: playing={t.get('playing')} bpm={t.get('bpm')} pos={t.get('positionSamples')}")
    tm = snapshot.get("timing", {})
    lines.append(
        f"    timing: mode={tm.get('mode')} interval={tm.get('actualIntervalMs')}ms "
        f"displaySamples={tm.get('displaySamples')}"
    )
    ag = snapshot.get("audioGenerators", [{}])
    if ag:
        g = ag[0]
        lines.append(
            f"    audio: {g.get('waveform')} freq={g.get('frequency')} "
            f"amp={g.get('amplitude')} generating={g.get('generating')}"
        )
    m = snapshot.get("metrics", {})
    lines.append(f"    metrics: fps={m.get('fps', 0):.1f} mem={m.get('memoryMB', 0):.1f}MB")
    logs = snapshot.get("logs", [])
    if logs:
        lines.append(f"    logs (last {min(5, len(logs))}):")
        for entry in logs[-5:]:
            lines.append(f"      [{entry.get('t', 0) / 1000:.2f}s] {entry.get('msg', '')}")
    return "\n".join(lines)


def print_report(results: list, json_output: bool = False):
    """Print the diagnostic report."""
    if json_output:
        print(json_module.dumps(results, indent=2, default=str))
        return

    passed = sum(1 for r in results if r["passed"])
    failed = len(results) - passed

    print(f"\n{'=' * 60}")
    print(" MULTISCOPER E2E DIAGNOSTIC REPORT")
    print(f" Scenarios: {passed}/{len(results)} passed", end="")
    if failed:
        print(f", {failed} FAILED")
    else:
        print()
    print(f"{'=' * 60}\n")

    for r in results:
        status = "PASS" if r["passed"] else "FAIL"
        print(f"{'✓' if r['passed'] else '✗'} [{status}] {r['name']}")

        if r.get("error"):
            print(f"  ERROR: {r['error']}")

        if not r["passed"]:
            for a in r.get("assertions", []):
                mark = "✓" if a["passed"] else "✗"
                line = f"  {mark} {a['check']}"
                if a.get("detail"):
                    line += f" ({a['detail']})"
                line += f" — expected: {a['expected']}, actual: {a['actual']}"
                print(line)

            print("\n  Snapshot at failure:")
            print(format_snapshot_summary(r.get("snapshot", {})))
            print()

    if failed:
        sys.exit(1)


# ── Main ────────────────────────────────────────────────────────────────────


def load_scenarios(scenario_filter: str = "") -> list:
    """Load scenario definitions from YAML files."""
    if yaml is None:
        # Fallback: try to find JSON scenarios
        scenarios = []
        for f in sorted(SCENARIOS_DIR.glob("*.json")):
            with open(f) as fh:
                data = json_module.load(fh)
                if isinstance(data, list):
                    scenarios.extend(data)
        if not scenarios:
            print("ERROR: PyYAML not installed and no JSON scenarios found.", file=sys.stderr)
            print("Install: pip install pyyaml", file=sys.stderr)
            sys.exit(1)
        return scenarios

    scenarios = []
    files = sorted(SCENARIOS_DIR.glob("*.yaml")) + sorted(SCENARIOS_DIR.glob("*.yml"))
    for f in files:
        if scenario_filter and scenario_filter not in f.stem:
            continue
        with open(f) as fh:
            data = yaml.safe_load(fh)
            if isinstance(data, list):
                scenarios.extend(data)
    return scenarios


STEP_KEYS = ({"action"}, {"action", "wait_for"}, {"check"}, {"check", "hold_for"})
SETUP_WAITS = ("", "waveform_data", "settle", "silence")


def _unknown_names(scenario: dict) -> list[str]:
    """Checks, actions, step shapes and setup waits a scenario uses that the runner does not implement."""
    steps = scenario.get("steps") or []
    checks = list(scenario.get("assertions", []))
    actions: list[str] = []
    shapes = [f"step {sorted(step)}" for step in steps if set(step) not in STEP_KEYS]
    for step in steps:
        checks += _as_list(step.get("check", [])) + _as_list(step.get("wait_for", []))
        actions += list(step.get("action", {}))
    wait_for = scenario.get("setup", {}).get("wait_for", "")
    if wait_for not in SETUP_WAITS:
        shapes.append(f"setup wait_for '{wait_for}'")
    unknown = [f"check '{c.get('check')}'" for c in checks if c.get("check") not in CHECKS]
    return shapes + unknown + [f"action '{a}'" for a in actions if a not in ACTIONS]


def print_dry_run(scenarios: list) -> None:
    """List the scenarios; exits 1 when any uses a check, action or step shape the runner lacks."""
    print(f"Parsed {len(scenarios)} scenarios:")
    invalid = 0
    for s in scenarios:
        steps = s.get("steps") or []
        if steps:
            n_checks = sum(1 for st in steps if "check" in st)
            n_actions = sum(1 for st in steps if "action" in st)
            print(f"  - {s.get('name', 'unnamed')} ({n_actions} actions, {n_checks} checkpoints)")
        else:
            print(f"  - {s.get('name', 'unnamed')} ({len(s.get('assertions', []))} assertions)")
        for problem in _unknown_names(s):
            invalid += 1
            print(f"      unknown {problem}")
    if invalid:
        sys.exit(1)


def main():
    parser = argparse.ArgumentParser(description="MultiScoper E2E Scenario Runner")
    parser.add_argument("--scenario", default="", help="Filter by scenario file name")
    parser.add_argument("--json", action="store_true", help="Output JSON report")
    parser.add_argument("--dry-run", action="store_true", help="Parse scenarios only")
    parser.add_argument("--url", default=URL, help="Harness URL")
    args = parser.parse_args()

    scenarios = load_scenarios(args.scenario)
    if not scenarios:
        print("No scenarios found in", SCENARIOS_DIR, file=sys.stderr)
        sys.exit(1)

    if args.dry_run:
        print_dry_run(scenarios)
        return

    client = MultiScoperTestClient(args.url)
    try:
        client.wait_for_harness(max_retries=5, delay=1.0)
    except HarnessConnectionError:
        print(f"ERROR: Test harness not running at {args.url}", file=sys.stderr)
        print("Start it with:", file=sys.stderr)
        print(
            '  "./build/dev/test_harness/MultiScoperTestHarness_artefacts/Debug/'
            'MultiScoper Test Harness.app/Contents/MacOS/MultiScoper Test Harness" &',
            file=sys.stderr,
        )
        sys.exit(1)

    results = [run_scenario(client, scenario) for scenario in scenarios]
    print_report(results, json_output=args.json)


if __name__ == "__main__":
    main()
