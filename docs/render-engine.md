# Render Engine Architecture

The render engine provides GPU-accelerated waveform visualization with per-waveform post-processing effects.

## Architecture

```
WaveformGLRenderer (juce::OpenGLRenderer)
  │
  ├── collectWaveformsToRender()  ← gathers data under SpinLock
  │
  └── renderWithEngine()          ← under WriteLock
        │
        └── RenderEngine
              ├── RenderBootstrapper   (composite/blit shaders, fullscreen quad)
              ├── EffectPipeline       (FBO pool, scene FBO, effect chain)
              │     ├── FramebufferPool
              │     ├── EffectChain    (ordered list of post-process steps)
              │     └── PostProcessEffect instances (Bloom, Trails, etc.)
              ├── WaveformPass         (shader registry, grid renderer)
              │     ├── ShaderRegistry (factory for WaveformShader instances)
              │     └── GridRenderer
              └── WaveformRenderState  (per-waveform: visual config, history FBO, timing)
```

## Thread Safety

| Thread | Role | Lock |
|-|-|-|
| Message | Updates waveform data, config | `dataLock_` (SpinLock) for WaveformRenderData; `engineLock_` (ReadLock) for RenderEngine config |
| OpenGL | Rendering | `engineLock_` (WriteLock) for full render pass; no internal SpinLock needed during render |

- `WaveformGLRenderer::updateWaveform()` — message thread writes under `dataLock_`
- `WaveformGLRenderer::renderOpenGL()` — GL thread reads under `dataLock_`, renders under `engineLock_` WriteLock
- `WaveformGLRenderer::performRenderEngineOperation()` — message thread accesses RenderEngine under `engineLock_` ReadLock

## Per-Frame Render Flow

1. `renderOpenGL()` — compute delta time, resize if needed
2. `collectWaveformsToRender()` — snapshot waveform data under SpinLock
3. `renderWithEngine()` — under WriteLock:
   a. `syncWaveforms(activeIds)` — remove stale waveform states
   b. `beginFrame(dt)` — clear scene FBO
   c. For each waveform:
      - `registerWaveform` / `setWaveformConfig` if needed
      - `renderWaveform(data)`:
        - `prepareRender()` — update timing, disable depth test
        - `renderGrid()` — if grid enabled, render grid lines in pane viewport
        - `renderWaveformLayer()`:
          - Render geometry to waveformFBO via WaveformPass
          - Apply per-waveform post-processing via EffectPipeline
          - Composite result onto sceneFBO
   d. `endFrame()` — apply global effects, blit scene to screen

## Shader System

Four built-in shaders, each with GPU (OpenGL) and software (juce::Graphics) paths:

| Shader | ID | Description |
|-|-|-|
| BasicShader | `basic` | Line with glow passes |
| NeonGlowShader | `neon_glow` | Neon glow effect |
| GradientFillShader | `gradient_fill` | Area fill under waveform |
| DualOutlineShader | `dual_outline` | Double concentric outlines |

Shaders are lazy-compiled: only `basic` compiles at startup; others compile on first use.

A user picks a shader through a visual preset: `VisualConfiguration::getPreset(id).shaderType` is the only
source of an oscillator's shader, and `WaveformComponent::setVisualPresetId` derives the shader id both
render paths use from it. Each shader has a style preset of its own id (`neon_glow`, `dual_outline`,
`gradient_fill`); `TraceStyles.EveryRegisteredShaderCanBeChosenThroughAPreset` fails when a registered
shader has none.

### Adding a Shader

1. Create `include/rendering/shaders/MyShader.h` inheriting `WaveformShader`
2. Create `src/rendering/shaders/MyShader.cpp` with `compile()`, `render()`, `renderSoftware()`
3. Add GLSL source files to `resources/shaders/` and register in `CMakeLists.txt` binary data
4. Register in `ShaderRegistry::registerBuiltInShaders()`
5. Add to `ShaderType` enum and `shaderTypeToId()`/`idToShaderType()`
6. Add source files to `cmake/Sources.cmake`

## Post-Processing Effects

8 effects, each implementing `PostProcessEffect`, applied in this order (trails first, by
`EffectPipeline`; the rest by `EffectChain`):

| Effect | Settings struct | Description |
|-|-|-|
| Trails | `TrailSettings` | Persistence: a ping-ponged pair of RGBA16F history FBOs per waveform; `decay` is the share of coverage lost per 1/60 s, applied per unit of time so a trail lasts as long at any frame rate |
| Bloom | `BloomSettings` | Threshold on light (colour × coverage), `downsampleSteps` blur levels averaged so `intensity` is the glow's share of the trace's light |
| RadialBlur | `RadialBlurSettings` | Zoom/radial blur |
| TiltShift | `TiltShiftSettings` | Fake depth of field |
| ColorGrade | `ColorGradeSettings` | Brightness, contrast, saturation, temperature, tint; lift/gain (black shadows and white highlights are neutral) |
| ChromaticAberration | `ChromaticAberrationSettings` | RGB channel offset |
| Vignette | `VignetteSettings` | Edge darkening |
| FilmGrain | `FilmGrainSettings` | Animated noise, strongest in mid-tones and none on black or on HDR highlights |

Every effect reads and writes the waveform layer's straight alpha: `rgb` is colour (above 1 for an
HDR core), `a` is coverage in [0, 1]. Effects that add light together (trails, bloom) work on
`rgb * a` and divide back by the new coverage, skipping coverage below 1/4096.

Trails are in no built-in preset: on a free-running display the trace moves every frame, so
persistence fills the band it rolls through with a solid block (`TrailsFade.NoBuiltInPresetSmearsARollingDisplay`).

Effects are lazy-compiled and configured per-frame via `EffectChain`.

## Visual Configuration

`VisualConfiguration` aggregates all per-waveform visual settings:
- Shader type selection
- All 8 post-processing effect settings
- Compositing blend mode and opacity
- Preset identifier

Presets: `default`, `vector_scope` (bloom, film grain, colour grade) and the trace styles `neon_glow`,
`dual_outline`, `gradient_fill` (the default look with another shader). Serialized via
`toValueTree()`/`fromValueTree()`.

## Framebuffer Management

- `FramebufferPool` — owns waveformFBO (per-waveform scratch) and pingPong FBOs (effect chain)
- `sceneFBO` — accumulates all composited waveforms
- Per-waveform `historyFBO` + `nextHistoryFBO` (RGBA16F) — trails read one and write the other, then swap
- All FBOs resize on window resize
