# MultiScoper libFuzzer Targets

Coverage-guided fuzzers for MultiScoper's two untrusted-input ingress points
(the DAW-persisted state XML, fuzzed twice: parse, and parse/save round trip).
Design rationale and triage workflow live in
`docs/decisions/010-fuzz-targets.md`.

## Targets

| Binary | Exercises | Seed corpus |
|--------|-----------|-------------|
| `fuzz_multiscoper_state_fromxml`         | `multiscoper::MultiScoperState::fromXmlString` (DAW-persisted XML loader, `src/core/MultiScoperState.cpp:73`) | `fuzz/corpus/multiscoper_state/` |
| `fuzz_multiscoper_state_roundtrip`       | `fromXmlString(toXmlString(fromXmlString(x)))` succeeds and re-serialises byte for byte (no dropped oscillators or reset parameters on save/load) | `fuzz/corpus/multiscoper_state/` |
| `fuzz_plugin_test_server_state`    | `nlohmann::json::parse` path shared by every `src/tools/test_server/*Handler.cpp`          | `fuzz/corpus/test_server_state/` |

## Toolchain Requirements

**Supported:** mainline LLVM Clang ≥ 14 on Linux, or Homebrew-installed
LLVM on macOS. CI uses LLVM 23, the project's pinned LLVM major (ADR-006).

**NOT supported:** AppleClang (the system `clang++` on macOS). AppleClang
does not ship a working libFuzzer runtime — configuring with
`MULTISCOPER_BUILD_FUZZERS=ON` under AppleClang triggers a CMake `fatal_error`
with this exact message.

On macOS, install mainline LLVM:

```bash
brew install llvm@23
```

This installs `clang++` at `/opt/homebrew/opt/llvm@23/bin/clang++` on Apple
Silicon (or `/usr/local/opt/llvm@23/bin/clang++` on Intel); it is the same
LLVM the clang-tidy gate uses. Do **not** add it
to `PATH` globally — only use it via `-DCMAKE_CXX_COMPILER=...` for the
fuzz build so your regular MultiScoper builds continue to use AppleClang.

## Build and Run Locally

Configure a dedicated build directory with the fuzzers on and tests /
plugin-copy off:

```bash
cmake -B build/fuzz \
  -DCMAKE_C_COMPILER=/opt/homebrew/opt/llvm@23/bin/clang \
  -DCMAKE_CXX_COMPILER=/opt/homebrew/opt/llvm@23/bin/clang++ \
  -DMULTISCOPER_BUILD_FUZZERS=ON \
  -DMULTISCOPER_BUILD_TESTS=OFF \
  -DMULTISCOPER_COPY_PLUGIN_AFTER_BUILD=OFF
```

(On Linux, point the compilers at `clang-23` / `clang++-23` or whichever LLVM
you installed. Add `-G Ninja` if you want Ninja.)

Build one target at a time:

```bash
cmake --build build/fuzz --target fuzz_multiscoper_state_fromxml
cmake --build build/fuzz --target fuzz_multiscoper_state_roundtrip
cmake --build build/fuzz --target fuzz_plugin_test_server_state
```

Run — each binary takes the seed corpus as its first positional argument
and libFuzzer flags after it. `-max_total_time` is in seconds.

```bash
./build/fuzz/fuzz/fuzz_multiscoper_state_fromxml \
    fuzz/corpus/multiscoper_state/ \
    -max_total_time=60

./build/fuzz/fuzz/fuzz_multiscoper_state_roundtrip \
    fuzz/corpus/multiscoper_state/ \
    -max_total_time=60

./build/fuzz/fuzz/fuzz_plugin_test_server_state \
    fuzz/corpus/test_server_state/ \
    -max_total_time=60
```

Useful libFuzzer flags:

* `-runs=N` — stop after N executions instead of on a timer.
* `-print_final_stats=1` — dump coverage stats at the end.
* `-artifact_prefix=crashes/` — write `fuzz-<hash>.crash` files under
  `crashes/` (default is the current directory).
* `-jobs=N` — run N parallel workers.

## Reproducing a Crash

If the fuzzer prints a stack trace and writes `fuzz-<hash>`, replay the
exact input by passing the file as the only positional argument:

```bash
./build/fuzz/fuzz/fuzz_multiscoper_state_fromxml fuzz-<hash>
```

libFuzzer will minimize the input and re-print the trace. Add the
minimized artifact to the seed corpus once the bug is fixed so the
regression stays covered.

## CI

The `.github/workflows/fuzz.yml` workflow runs all three targets nightly at
02:00 UTC on `ubuntu-24.04` with LLVM 23 for 5 minutes each. Crashes
fail the workflow and upload artifacts under the `fuzz-crashes` name.
Trigger manually with the "Run workflow" button if needed.
