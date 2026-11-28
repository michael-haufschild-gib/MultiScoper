"""
E2E coverage for plugin scanner cycles (Primitive 2.7).

Ableton / Bitwig / Studio One run a plugin scanner at startup that
instantiates, probes (getName, bus layouts, parameter list), and destroys
every plugin on disk.  The old harness only added tracks once at startup,
so the full construct / prepare / destroy cycle in rapid succession was
never exercised.  Bugs in this path show up as:

  - Registry leak: `InstanceRegistry::registerInstance` runs but the
    matching `unregisterInstance` never fires on abort.
  - UUID collisions from the SourceId allocator.
  - `PluginFactory::getInstance` singleton state that bleeds between
    scans (e.g., stale shader-registry handles).

The new `POST /daw/scanCycle` endpoint repeats `addTrack -> read state
-> removeTrack` N times without ever calling processBlock on the added
track.  This test runs 200 cycles and asserts:

  1. Track count returns to the pre-scan baseline (no leaked tracks).
  2. Source list returns to the pre-scan baseline (no leaked sources).
  3. Live heap (allocated, not freed) stays flat: memory a scan leaves held
     is multiplied by every plugin a host scans and every project it loads.
"""

from __future__ import annotations

import pytest
from multiscoper_test_utils import MultiScoperTestClient


def _scan_cycle(client: MultiScoperTestClient, cycles: int, name: str = "ScanTrack") -> dict:
    # Scans include full plugin construct/destroy/register/unregister — ~50ms per
    # cycle on a warm debug build.  Scale the client timeout to match the server's
    # own scanCycle timeout (handleDawScanCycle caps at 2s base + 50ms/cycle, up
    # to 60s), with 10s slack for client-side request setup and response decoding.
    timeout = min(70.0, 12.0 + cycles * 0.05)
    resp = client._post_json("/daw/scanCycle", {"cycles": cycles, "name": name}, timeout=timeout)
    assert resp is not None, f"scanCycle failed: {resp}"
    assert resp.get("success"), f"scanCycle failed: {resp}"
    return resp.get("data", {})


def _heap_in_use_mb(client: MultiScoperTestClient) -> float:
    metrics = client.metrics_current()
    assert metrics is not None, "metrics endpoint unavailable"
    heap = metrics.get("heapInUseMB")
    if heap is None:
        pytest.fail("this platform reports no heap statistics (heapInUseMB); memory growth cannot be measured")
    return float(heap)


class TestScanCycle:
    def test_baseline_is_restored_after_scan(self, client: MultiScoperTestClient):
        """
        Primary correctness gate: after N scans the track count and
        source count must be identical to what they were before.
        """
        baseline_tracks = len(client.get_tracks())
        baseline_sources = len(client.get_sources())

        data = _scan_cycle(client, cycles=200, name="RegressionScanTrack")
        assert data.get("completed") == 200, data
        assert data.get("trackCount") == baseline_tracks, (
            f"Track count drifted: baseline={baseline_tracks}, post-scan={data.get('trackCount')}"
        )

        # Source list is async via callAsync — poll.
        def source_count_restored():
            return len(client.get_sources()) == baseline_sources

        client.wait_until(
            source_count_restored,
            timeout_s=10.0,
            desc=f"source count to return to baseline ({baseline_sources})",
        )

    def test_memory_growth_bounded(self, client: MultiScoperTestClient):
        """
        Bug caught: each instance a scan loaded reconfigured every running
        instance's capture buffer and parked the replaced ~1 MB buffers until a
        later reconfigure: 200 cycles held ~950 MB (4.8 MB/cycle). Measured as
        live heap, so pages the allocator keeps after a free do not count; a
        warm-up burst lets one-off caches (fonts, registry maps) settle first.
        Fixed, 200 cycles add ~0.3 MB (harness log capture filling its ring).
        """
        _scan_cycle(client, cycles=20, name="WarmupScanTrack")
        before = _heap_in_use_mb(client)

        _scan_cycle(client, cycles=200, name="MemoryScanTrack")
        growth = _heap_in_use_mb(client) - before

        assert growth < 2.0, f"200 scan cycles left {growth:.2f} MB of heap held (expected under 2 MB)"

    def test_small_scan_burst(self, client: MultiScoperTestClient):
        """Sanity: a 10-cycle run also cleans up fully."""
        baseline_tracks = len(client.get_tracks())
        data = _scan_cycle(client, cycles=10, name="SmallBurst")
        assert data.get("completed") == 10
        assert data.get("trackCount") == baseline_tracks


class TestScanCycleValidation:
    def test_reject_zero_cycles(self, client: MultiScoperTestClient):
        resp = client._post("/daw/scanCycle", {"cycles": 0, "name": "x"})
        assert resp.status_code == 400

    def test_reject_negative_cycles(self, client: MultiScoperTestClient):
        resp = client._post("/daw/scanCycle", {"cycles": -5, "name": "x"})
        assert resp.status_code == 400

    def test_reject_excessive_cycles(self, client: MultiScoperTestClient):
        """Cap at 10,000 — above that the handler rejects outright to
        avoid DoS-ing the harness with a single request."""
        resp = client._post("/daw/scanCycle", {"cycles": 100_000, "name": "x"})
        assert resp.status_code == 400
