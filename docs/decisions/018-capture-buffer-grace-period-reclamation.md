# ADR-018: Grace-Period Reclamation and Layout-Keeping Reconfigure for Capture Buffers

## Status

Accepted. Supersedes ADR-002.

## Context

`DecimatingCaptureBuffer` replaces its `SharedCaptureBuffer` and `ProcessingContext` on
reconfigure. The audio thread's `write()` and the lock-free `readSnapshot()` paths (ADR-013)
use the published raw pointers, so a replaced pair must outlive every access still using it.

ADR-002 kept replaced pairs in a timestamped graveyard for 2 s, swept only inside the next
`reconfigure()` (no periodic sweep ever existed). The process-wide `MemoryBudgetManager`
reconfigured every registered buffer on each register/unregister, so a host loading or
scanning N instances made O(N²) ~1 MB allocations, emptied every running scope each time, and
after the burst kept the replaced buffers indefinitely: 200 harness scan cycles held ~950 MB.

## Decision

1. **Reconfigure only when the layout changes.** `configure()` / `setQualityPreset()`
   reallocate only when source rate, decimation ratio, capture rate or capacity change (the
   only inputs that size the buffer). Otherwise the new settings are stored and the captured
   audio stays. `clear()` always starts a fresh buffer.
2. **Free replaced pairs after a grace period, not a timeout.** Every raw-pointer access opens
   a `RawAccessScope` (relaxed increment + seq_cst fence) before reading the published pointers;
   `reconfigure()` publishes the new pair, issues a seq_cst fence, waits until the in-flight
   count is zero, then frees the old pair. By the fence pairing (Dekker), each access either is
   counted or reads the new pointers. The audio thread never waits; the message thread waits
   for at most one block (bounded at 200 ms). If the bound expires, the pair goes to
   `retired_` and is freed by the next reconfigure that observes no access, or with the
   object.
3. **Only a prepared instance publishes to the shared budget manager.** The processor no
   longer publishes its unprepared placeholder rate at construction or on state restore;
   registration reads the capture config when it runs, not when `prepareToPlay` queued it.

## Consequences

- Loading, scanning or removing instances no longer touches other instances' buffers unless
  the budget's effective quality actually changes.
- Memory returns to one buffer per instance right after a reconfigure.
- Any new raw-pointer access path must open a `RawAccessScope`; accesses must stay short
  (no blocking inside the scope).

## Verification

- `tests/test_decimating_capture_buffer_edge.cpp`: replaced buffer freed at once; same-layout
  configure keeps captured audio; concurrent writer + snapshot reader during 30 reconfigures,
  nothing held afterwards.
- `tests/test_memory_budget_manager.cpp`: instances coming and going keep others' captures.
- `tests/test_plugin_processor_lifecycle.cpp`: another instance loading (state restore before
  prepare) leaves a running instance's capture and the shared rate alone.
- `tests/e2e/test_plugin_scan.py::test_memory_growth_bounded`: live heap (`heapInUseMB`) after
  200 scan cycles grows < 2 MB (measured +0.27 MB; was +4.8 MB/cycle RSS).
