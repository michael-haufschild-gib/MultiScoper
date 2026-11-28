# MultiScoper

**Multi-track audio oscilloscope plugin for engineers and producers.**

[![Build and Test](https://github.com/michael-haufschild-gib/MultiScoper/actions/workflows/build_and_test.yml/badge.svg)](https://github.com/michael-haufschild-gib/MultiScoper/actions/workflows/build_and_test.yml)
[![License: GPL-3.0](https://img.shields.io/badge/License-GPL--3.0-blue.svg)](LICENSE)
[![C++20](https://img.shields.io/badge/C%2B%2B-20-blue.svg)](https://en.cppreference.com/w/cpp/20)
[![JUCE 9](https://img.shields.io/badge/JUCE-9.0.6-green.svg)](https://juce.com)

MultiScoper is a real-time audio visualization platform that lets you analyze multiple audio sources simultaneously. Drop it on any track in your DAW — each instance registers as a signal source, and a single aggregator displays all waveforms together with sample-accurate timing.

## Features

- **Multi-track visualization** — unlimited simultaneous audio sources, rendered in a single view
- **Per-oscillator signal processing** — Stereo, Mono, Mid, Side, Left, Right modes
- **Cross-instance communication** — plugin instances auto-discover each other across DAW tracks
- **Trace styles** — Default, Neon Glow, Dual Outline and Gradient Fill, picked per oscillator from the visual preset dropdown; each draws the same with or without the GPU
- **Hover help** — controls explain themselves (and name their shortcuts) in tooltips, switchable for every instance under Options → Interface; animations follow the system's Reduce Motion setting
- **OpenGL-accelerated rendering** — GPU-composited waveforms at 60 fps
- **Post-processing pipeline** — Bloom, Vignette, Film Grain, Chromatic Aberration, Trails, and more
- **Flexible layout** — multi-pane waveform display with drag-and-drop oscillator assignment
- **Theming** — custom color schemes with live preview
- **Timing modes** — time-based and melodic (beat-synced) waveform display
- **Edge trigger** — rising, falling or both, at a level you drag on the scope or type in the sidebar; each trace shows TRIG'D or AUTO
- **Hold and scroll back** — freeze the display and move back through recent history
- **Crosshair readout** — time, musical position and each channel's level under the pointer

## Formats

| Format | Platform |
|-|-|
| VST3 | macOS, Windows, Linux |
| Audio Unit | macOS |
| CLAP | macOS, Windows, Linux |
| Standalone | macOS, Windows, Linux |

## Building

**Prerequisites:** CMake 3.31+, C++20 compiler (Clang 14+, GCC 11+, MSVC 2019+), Ninja (recommended)

```bash
# Configure and build (Debug)
cmake --preset dev
cmake --build --preset dev

# Run tests
ctest --preset dev

# Release build
cmake --preset release
cmake --build --preset release
```

Build artifacts:
- **VST3:** `build/dev/MultiScoper_artefacts/Debug/VST3/MultiScoper.vst3`
- **AU:** `build/dev/MultiScoper_artefacts/Debug/AU/MultiScoper.component`
- **Standalone:** `build/dev/MultiScoper_artefacts/Debug/Standalone/MultiScoper.app`

See [docs/building.md](docs/building.md) for detailed build instructions and platform-specific notes.

## Architecture

MultiScoper follows a strict layered architecture enforced by automated lint:

```
plugin/      Entry points (AudioProcessor, AudioProcessorEditor)
  |
ui/          User interface (Components, Panels, Dialogs, Layout)
  |
rendering/   OpenGL visualization (Shaders, Effects, Render Engine)
  |
core/        Business logic (Oscillator, State, Registry, DSP)
```

Higher layers depend on lower layers, never the reverse. See [docs/architecture.md](docs/architecture.md) for details.

## Tech Stack

- **Language:** C++20
- **Framework:** [JUCE 9.0.6](https://juce.com)
- **Graphics:** OpenGL 3.3 / GLSL 3.30
- **Build:** CMake 3.31+ with presets, CPM for dependencies
- **Testing:** GoogleTest (unit), custom HTTP test harness (E2E)
- **CI:** GitHub Actions (macOS, Windows, Linux) with pluginval, code coverage, and RealtimeSanitizer

## Documentation

| Guide | Description |
|-|-|
| [Architecture](docs/architecture.md) | Layer boundaries, class patterns, where to put new code |
| [Building](docs/building.md) | Build presets, dependencies, platform setup |
| [Development](docs/development.md) | Development workflow and conventions |
| [Testing](docs/testing.md) | Unit tests, E2E test harness, test patterns |
| [Shaders](docs/shaders.md) | Adding GPU-accelerated waveform shaders |
| [API](docs/api.md) | Test harness HTTP API reference |

## Development workflow

MultiScoper is developed with AI-assisted tooling (primarily [Claude Code](https://claude.ai/claude-code)) operating under the project's lint and test gates:

- every commit passes through a pre-commit hook whose every check is an error: for C++ formatting, clang-tidy, file/function size, test quality, source registry, placeholder detection, architecture boundaries, comment quality, forbidden-pattern ratchets (ADR-019) and harness MT-dispatch capture rules (ADR-016); for Python, Ruff lint and formatting (ADR-017) and the e2e test-quality lint — see [`scripts/pre-commit`](scripts/pre-commit);
- every push runs the same lint gate plus a multi-platform build (macOS, Windows, Linux), `pluginval` validation at strictness level 10, unit tests, and RealtimeSanitizer on audio-path tests — see [`.github/workflows/build_and_test.yml`](.github/workflows/build_and_test.yml);
- architectural layer boundaries are enforced by [`scripts/architecture_lint.py`](scripts/architecture_lint.py) and documented in [ADR-005](docs/decisions/005-architecture-lint-enforcement.md);
- CI failures are investigated by humans, not auto-routed to AI agents — see [ADR-007](docs/decisions/007-ci-failure-triage.md).

See [`docs/development.md`](docs/development.md) for the full workflow.

## License

This project is licensed under the [GNU General Public License v3.0](LICENSE).
