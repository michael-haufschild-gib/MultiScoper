# Testing Guide

**Purpose**: How to write and run tests for this JUCE audio plugin.

**Tech Stack**: GoogleTest (unit tests), Test Harness HTTP API (E2E tests)

---

## Testing Architecture

```
tests/                      # Unit tests (GoogleTest)
├── test_oscillator.cpp     # Model tests
├── test_signal_processor.cpp
├── test_timing_engine.cpp
├── test_multiscoper_button.cpp   # UI component tests
└── ...

test_harness/               # E2E test infrastructure
├── src/
│   ├── TestTrack.cpp
│   ├── TestHttpServer.cpp
│   └── TestUIController.cpp
└── include/
```

---

## Unit Testing (GoogleTest)

### How to Write a Unit Test

**Location**: `tests/test_{name}.cpp`

**Template**:
```cpp
/*
    MultiScoper - {ClassName} Tests
*/

#include <gtest/gtest.h>
#include "core/MyClass.h"  // Include what you're testing

using namespace multiscoper;

class MyClassTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        // Called before each test
    }

    void TearDown() override
    {
        // Called after each test
    }

    // Test fixtures
    MyClass instance_;
};

// Test naming: {Behavior}_{Condition}
TEST_F(MyClassTest, DefaultConstruction)
{
    MyClass obj;
    EXPECT_TRUE(obj.getId().isValid());
    EXPECT_EQ(obj.getValue(), 0);
}

TEST_F(MyClassTest, SetterUpdatesValue)
{
    instance_.setValue(42);
    EXPECT_EQ(instance_.getValue(), 42);
}

TEST_F(MyClassTest, InvalidInput_ReturnsError)
{
    EXPECT_FALSE(instance_.setInvalidValue(-1));
}
```

**Key Points**:
- Use `TEST_F` with fixture class for shared setup
- Use `TEST` for standalone tests
- Name tests descriptively: `{What}_{Condition}` or `{Action}_{ExpectedResult}`

### UI Component Test Pattern

UI components require JUCE initialization:

```cpp
#include <gtest/gtest.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "ui/components/MultiScoperButton.h"
#include "ui/theme/ThemeManager.h"
#include "TestElementRegistry.h"

using namespace multiscoper;

class MultiScoperButtonTest : public ::testing::Test
{
protected:
    void SetUp() override { themeManager_ = std::make_unique<ThemeManager>(); }
    void TearDown() override { themeManager_.reset(); }

    ThemeManager& getThemeManager() { return *themeManager_; }

private:
    std::unique_ptr<ThemeManager> themeManager_;
};

TEST_F(MultiScoperButtonTest, Construction)
{
    // MultiScoperButton takes an IThemeService& first; text and testId are optional.
    // See include/ui/components/MultiScoperButton.h for all overloads.
    MultiScoperButton button(getThemeManager(), "Click Me", "test_button");

    EXPECT_EQ(button.getText(), "Click Me");
    EXPECT_TRUE(button.isEnabled());
}

TEST_F(MultiScoperButtonTest, TestIdRegistration)
{
    MultiScoperButton button(getThemeManager(), "Test", "my_test_id");

    auto* found = multiscoper::test::TestElementRegistry::getInstance()
                      .findElement("my_test_id");
    EXPECT_EQ(found, &button);
}

TEST_F(MultiScoperButtonTest, ClickCallback)
{
    MultiScoperButton button(getThemeManager());
    bool clicked = false;

    button.onClick = [&clicked]() { clicked = true; };
    button.triggerClick();

    EXPECT_TRUE(clicked);
}
```

### Mock/Dummy Pattern

For testing with dependencies:

```cpp
// Dummy implementation of interface
class DummyRegistry : public IInstanceRegistry
{
public:
    SourceId registerInstance(const juce::String&,
                              std::shared_ptr<SharedCaptureBuffer>,
                              const juce::String&, int, double) override
    {
        return SourceId::generate();
    }

    void unregisterInstance(const SourceId&) override {}

    std::vector<SourceInfo> getAllSources() const override
    {
        return testSources_;  // Return test data
    }

    // ... implement other methods ...

    // Test control
    std::vector<SourceInfo> testSources_;
};

TEST_F(MyComponentTest, UsesRegistry)
{
    DummyRegistry registry;
    registry.testSources_ = { /* test data */ };

    MyComponent component(registry);
    // Test component behavior with mock data
}
```

---

## Running Tests

### All Unit Tests
```bash
ctest --preset dev
```

### Specific Test
```bash
# Run tests matching pattern
ctest --preset dev -R "Oscillator"

# Run single test binary with filter
./build/dev/MultiScoperTests --gtest_filter="OscillatorTest.*"
```

### Verbose Output
```bash
ctest --preset dev --output-on-failure
```

### List Available Tests
```bash
./build/dev/MultiScoperTests --gtest_list_tests
```

---

## Test Naming Conventions

| Pattern | Example | When to Use |
|---------|---------|-------------|
| `test_{class}.cpp` | `test_oscillator.cpp` | One class per file |
| `test_{feature}_{aspect}.cpp` | `test_timing_config.cpp` | Feature-specific tests |

### Test Case Naming

```cpp
// Good: Descriptive behavior
TEST_F(OscillatorTest, IdGeneration)
TEST_F(OscillatorTest, DefaultValues)
TEST_F(OscillatorTest, SettersAndGetters)
TEST_F(OscillatorTest, ProcessingModeConversion)

// Bad: Vague names
TEST_F(OscillatorTest, Test1)
TEST_F(OscillatorTest, Works)
```

---

## Adding a New Test File

### Step 1: Create Test File
```cpp
// tests/test_myfeature.cpp

#include <gtest/gtest.h>
#include "core/MyFeature.h"

using namespace multiscoper;

class MyFeatureTest : public ::testing::Test { };

TEST_F(MyFeatureTest, BasicBehavior)
{
    // ...
}
```

### Step 2: Update CMakeLists.txt
Tests are auto-discovered via glob in CMakeLists.txt, but verify:
```cmake
# In CMakeLists.txt, tests section
file(GLOB TEST_SOURCES "tests/test_*.cpp")
```

### Step 3: Build and Run
```bash
cmake --build --preset dev
ctest --preset dev -R "MyFeature"
```

---

## E2E Testing with Test Harness

### Build Test Harness
```bash
cmake --preset dev -DMULTISCOPER_BUILD_TEST_HARNESS=ON
cmake --build --preset dev --target MultiScoperTestHarness
```

### Start Harness

```bash
"./build/dev/test_harness/MultiScoperTestHarness_artefacts/Debug/MultiScoper Test Harness.app/Contents/MacOS/MultiScoper Test Harness" &
```

The harness keeps preferences, themes and presets in a temp folder of its own (printed as "Plugin data
directory" at start, deleted at shutdown), so every run starts from the defaults and the user's own
MultiScoper data is never read or changed.

### Python E2E Test Pattern

Tests take fixtures from `tests/e2e/conftest.py` (`client`, `editor` with the editor open, `oscillator`,
`source_id`, `options_section`, ...) and talk to the harness through `MultiScoperTestClient`. Every wait
is a condition: `wait_until(predicate, timeout_s, desc)` raises `TimeoutError` naming what never happened.
List queries (`get_oscillators`, `get_panes`, `get_sources`, `get_tracks`, the `*_for_track` ones) raise
`HarnessQueryError` when the harness cannot answer (busy message thread, unknown track); `[]` always means
"none". Inside `wait_until` that error counts as "not yet" and is retried. `/state/reset` (the `editor`
fixture) also resets the run's user preferences, so every test starts from default status bar, tooltips
and new-instance layout.

```python
from multiscoper_test_utils import MultiScoperTestClient


def test_choosing_a_style_draws_with_it(editor: MultiScoperTestClient, oscillator: str):
    """Bug caught: the preset changed but the trace kept the basic shader."""
    editor.click("sidebar_oscillators_item_0_settings")
    editor.wait_for_visible("configPopup", timeout_s=3.0)
    assert editor.select_dropdown_item("configPopup_visualPresetDropdown", "neon_glow")
    editor.wait_until(
        lambda: editor.get_displayed_waveform()["shaderId"] == "neon_glow",
        timeout_s=3.0,
        desc="the waveform drawing with neon_glow",
    )
```

- Audio-dependent checks wait on processed audio, not time: `client.wait_for_new_audio()` lets one
  display window of the signal you just set play through (`samples=1024` for the peak meter).
- `scripts/e2e_test_lint.py` (ctest `E2ETestLint`, label `lint`) rejects skip/xfail, `time.sleep`
  in test files, and swallowed timeouts (`suppress(TimeoutError)`, `except TimeoutError: pass/continue`).

### YAML Scenarios

`tests/e2e/scenarios/*.yaml` run with `./tests/e2e/run_e2e --scenarios-only` (`--scenario <file>` for one
file, `scenario_runner.py --dry-run` to validate without a harness). A step is one of:

- `action: {...}` — a harness call; one the harness refuses ends the scenario. Add `wait_for: <checks>`
  when the next step builds on its result; not reaching it within 5 s ends the scenario.
- `check: [...]` — polled until every check passes (5 s), then recorded. Add `hold_for: 300ms` when the
  checks must also stay true, for something that must *not* happen after an action.

There is no fixed `wait:` step; the lint rejects one.

---

## Testing Patterns

### 1. Model Tests
Test domain logic in isolation:
```cpp
TEST_F(OscillatorTest, ProcessingModeAffectsOutput)
{
    Oscillator osc;
    osc.setProcessingMode(ProcessingMode::Mono);
    EXPECT_EQ(osc.getProcessingMode(), ProcessingMode::Mono);
}
```

### 2. State Serialization Tests
Ensure state survives save/load:
```cpp
TEST_F(MultiScoperStateTest, SerializationRoundTrip)
{
    MultiScoperState state;
    state.addOscillator(createTestOscillator());

    // Serialize
    auto data = state.serialize();

    // Deserialize
    MultiScoperState restored;
    restored.deserialize(data);

    EXPECT_EQ(restored.getOscillatorCount(), 1);
}
```

### 3. Listener Tests
Verify callbacks are triggered:
```cpp
class MockListener : public MyComponent::Listener
{
public:
    int callCount = 0;
    void onValueChanged(float value) override { callCount++; lastValue = value; }
    float lastValue = 0;
};

TEST_F(MyComponentTest, NotifiesListeners)
{
    MyComponent component;
    MockListener listener;
    component.addListener(&listener);

    component.setValue(42.0f);

    EXPECT_EQ(listener.callCount, 1);
    EXPECT_EQ(listener.lastValue, 42.0f);

    component.removeListener(&listener);
}
```

### 4. Boundary Tests
Test edge cases:
```cpp
TEST_F(OscillatorTest, OpacityClamping)
{
    Oscillator osc;

    osc.setOpacity(-0.5f);
    EXPECT_GE(osc.getOpacity(), 0.0f);

    osc.setOpacity(1.5f);
    EXPECT_LE(osc.getOpacity(), 1.0f);
}
```

---

## Common Mistakes

**Don't**: Test implementation details
```cpp
// Bad: Testing private state
EXPECT_EQ(component.internalBuffer_.size(), 1024);
```
**Do**: Test public behavior
```cpp
// Good: Testing observable behavior
EXPECT_EQ(component.getBufferCapacity(), 1024);
```

---

**Don't**: Forget to clean up listeners
```cpp
// Bad: Listener outlives component
component.addListener(&listener);
// listener goes out of scope while still registered
```
**Do**: Always remove listeners
```cpp
component.addListener(&listener);
// ... test ...
component.removeListener(&listener);
```

---

**Don't**: Write flaky timing-dependent tests
```cpp
// Bad: Arbitrary sleep
component.startAnimation();
std::this_thread::sleep_for(100ms);
EXPECT_TRUE(component.isAnimating());  // May fail!
```
**Do**: Test state directly or use proper synchronization

---

**Don't**: Use the user's data directories
```cpp
// Bad: reads and rewrites ~/Library/Application Support/MultiScoper/preferences.xml
GlobalPreferences prefs;
ThemeManager themes;
```
**Do**: Give every store a scratch location
```cpp
GlobalPreferences prefs{juce::File{}};            // in memory; or GlobalPreferences{tempDir.getChildFile("prefs.xml")}
ThemeManager themes{tempDir.getChildFile("themes")};
PresetManager presets{tempDir.getChildFile("presets")};
```
`MultiScoperPluginTestFixture` does this for you; `test::makeProcessor()` defaults to in-memory preferences.

---

## Quick Reference

| Command | Purpose |
|---------|---------|
| `ctest --preset dev` | Run all tests |
| `ctest --preset dev -R "Pattern"` | Run matching tests |
| `ctest --preset dev -V` | Verbose output |
| `./build/dev/MultiScoperTests --gtest_filter="*"` | Run with GoogleTest filter |
| `./build/dev/MultiScoperTests --gtest_list_tests` | List all tests |

---

## On-demand DAW integration tests (Reaper)

A third tier of tests hosts MultiScoper inside a real DAW (Reaper) via ReaScript Lua.
This catches bugs that only surface in a real host: VST3/AU/CLAP wrapper
divergence, DAW save/reload state round-trips, and transport-driven
`processBlock` cadence. Complementary to unit tests and the in-process test
harness; see [ADR 015](decisions/015-reaper-ondemand-integration-tests.md).

### Prerequisites

- Reaper installed at `/Applications/REAPER.app` on macOS (or set
  `REAPER_PATH=/path/to/REAPER`).
- MultiScoper built locally: `cmake --build --preset dev`.
- Plugin directory (for VST3): by default
  `build/dev/MultiScoper_artefacts/Debug/VST3`. Override with `MULTISCOPER_PLUGIN_DIR`.
- Reaper must have already scanned MultiScoper at least once
  (Preferences -> Plug-ins -> VST/AU/CLAP -> Re-scan).

### How to run

```bash
# Full suite
tests/reaper/run_reaper_tests.sh

# Single scenario (name without the .lua extension)
tests/reaper/run_reaper_tests.sh 02_cross_instance_discovery
```

Scenarios live in `tests/reaper/scenarios/*.lua`. Results land at
`/tmp/multiscoper_reaper_results.json`; the runner exits non-zero on any failure.

### When to run

- Before every release.
- After touching `PluginProcessor`, `PluginEditor`, or `InstanceRegistry`.
- After changing plugin state serialization (`MultiScoperState`).
- After changing build flags that affect any of VST3/AU/CLAP wrappers.

### How to interpret failures

1. Read the results JSON — each failed scenario includes a `detail` field with
   the Lua error message. The runner (`tests/reaper/run_reaper_tests.sh`) uses
   the `$RESULTS_FILE` env var as both the input override and the on-disk path
   (default `/tmp/multiscoper_reaper_results.json`), and exports
   `$MULTISCOPER_TEST_RESULTS_FILE` to the Lua driver so scenarios write to the
   same location.
2. Check Reaper's ReaScript console (Actions -> Show console) for
   `[run_all]`, `[reaper_test_lib]`, and scenario-specific log lines.
3. If a scenario fails with "no results written", Reaper never reached
   `flush_results` — usually a syntax error in a scenario file. Re-run with
   the single-scenario filter to isolate.
4. If a scenario reports `DEGRADED PASS`, the primary assertion path was
   not exercised (e.g. state format changed). Treat as a stale test, not a
   product bug.

### Not in CI

This suite is intentionally excluded from CI. Rationale:

- Reaper is not free to license or provision on CI runners.
- GUI automation is slow (seconds per scenario) and environment-sensitive
  (audio device selection, plugin-scan cache, window focus).
- Value is pre-release confidence; per-commit regression is already caught
  by unit tests and the in-process harness.

See [ADR 015](decisions/015-reaper-ondemand-integration-tests.md) for the
full decision record.
