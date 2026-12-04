/*
    MultiScoper - Waveform OpenGL Renderer Implementation
*/

#include "rendering/WaveformGLRenderer.h"

#if MULTISCOPER_ENABLE_OPENGL

    #include "rendering/RenderEngine.h"
    #include "rendering/ShaderRegistry.h"
    #include "rendering/WaveformShader.h"

    #include <chrono>
    #include <unordered_set>

namespace multiscoper
{

using namespace juce::gl;

    // Debug-only logging macro — no output in release builds
    // NOLINTNEXTLINE(bugprone-macro-parentheses)
    #define GL_LOG(msg) DBG("[GL] " << msg)

// Simple solid color shader for debug rendering
static const char* debugVertexShader = R"(
    #version 330 core
    in vec2 position;
    uniform mat4 projection;
    void main() {
        gl_Position = projection * vec4(position, 0.0, 1.0);
    }
)";

static const char* debugFragmentShader = R"(
    #version 330 core
    uniform vec4 color;
    out vec4 fragColor;
    void main() {
        fragColor = color;
    }
)";

WaveformGLRenderer::WaveformGLRenderer()
{
    GL_LOG("WaveformGLRenderer CREATED");
    DBG("WaveformGLRenderer created");
}

WaveformGLRenderer::~WaveformGLRenderer()
{
    // Ensure cleanup happens even if openGLContextClosing() callback wasn't invoked
    // (e.g., in headless test environments where JUCE callbacks may not fire).
    // Qualified call avoids virtual dispatch during destruction (the derived
    // vtable is gone; subclasses must cleanup in their own destructors).
    WaveformGLRenderer::openGLContextClosing();

    GL_LOG("WaveformGLRenderer DESTROYED");
    DBG("WaveformGLRenderer destroyed");
}

GpuStatus WaveformGLRenderer::getStatus() const
{
    return {
        .contextReady = contextReady_.load(),
        .engineReady = engineReady_.load(),
        .glMajor = glMajor_.load(),
        .glMinor = glMinor_.load(),
        .coreProfile = coreProfile_.load(),
    };
}

void WaveformGLRenderer::setContext(juce::OpenGLContext* context)
{
    GL_LOG("setContext called, context=" << (context ? "valid" : "nullptr"));
    context_ = context;
}

void WaveformGLRenderer::initializeRenderEngine()
{
    if (!useRenderEngine_ || !context_)
        return;

    const juce::ScopedWriteLock lock(engineLock_);
    renderEngine_ = std::make_unique<RenderEngine>();
    if (!renderEngine_->initialize(*context_))
    {
        GL_LOG("WARNING: RenderEngine initialization failed, falling back to basic rendering");
        DBG("WaveformGLRenderer: RenderEngine initialization failed");
        renderEngine_.reset();
    }
    else
    {
        // Seed the new engine's clear color from the cached theme background so
        // the first rendered frame matches the active theme.  Without this, a
        // GPU-enable or context recreation would flash transparent-black until
        // the next theme change pushed a fresh value.
        renderEngine_->setBackgroundColour(backgroundColour_);
        engineReady_.store(true);
        GL_LOG("RenderEngine initialized successfully");
        DBG("WaveformGLRenderer: RenderEngine initialized");
    }
}

void WaveformGLRenderer::newOpenGLContextCreated()
{
    GL_LOG("=== newOpenGLContextCreated CALLED ===");
    DBG("WaveformGLRenderer: OpenGL context created");
    cleanupPerformed_.store(false, std::memory_order_release);

    // The context the driver created decides what may run. Below MIN_GL_VERSION (Microsoft's
    // software OpenGL 1.1 in a VM or a Remote Desktop session, say) JUCE leaves the newer entry
    // points null, and the first shader compile would call through one. The engine then stays
    // down: getStatus() reports a context without an engine, and the editor switches to
    // software rendering.
    const auto version = context_ != nullptr ? context_->getVersion() : juce::OpenGLVersion{};
    glMajor_.store(version.major);
    glMinor_.store(version.minor);
    coreProfile_.store(context_ != nullptr && context_->getProfile() == juce::OpenGLContext::Profile::core);

    if (version >= MIN_GL_VERSION)
    {
        if constexpr (DEBUG_RENDER_MODE)
        {
            GL_LOG("DEBUG_RENDER_MODE enabled, compiling debug shader");
            compileDebugShader();
        }

        initializeRenderEngine();
    }
    else
    {
        GL_LOG("OpenGL " << version.major << "." << version.minor << " is older than " << MIN_GL_VERSION.major << "."
                         << MIN_GL_VERSION.minor << "; the render engine stays down");
    }

    // Initialize frame timing
    lastFrameTime_ = std::chrono::steady_clock::now();

    contextReady_.store(true);
    GL_LOG("contextReady_ set to TRUE");
}

bool WaveformGLRenderer::buildDebugShaderProgram()
{
    debugShader_ = std::make_unique<juce::OpenGLShaderProgram>(*context_);

    if (!debugShader_->addVertexShader(debugVertexShader))
    {
        GL_LOG("DEBUG SHADER: Vertex shader compilation FAILED: " << debugShader_->getLastError().toStdString());
        debugShader_.reset();
        return false;
    }
    GL_LOG("DEBUG SHADER: Vertex shader compiled OK");

    if (!debugShader_->addFragmentShader(debugFragmentShader))
    {
        GL_LOG("DEBUG SHADER: Fragment shader compilation FAILED: " << debugShader_->getLastError().toStdString());
        debugShader_.reset();
        return false;
    }
    GL_LOG("DEBUG SHADER: Fragment shader compiled OK");

    if (!debugShader_->link())
    {
        GL_LOG("DEBUG SHADER: Link FAILED");
        debugShader_.reset();
        return false;
    }
    GL_LOG("DEBUG SHADER: Link OK");

    return true;
}

void WaveformGLRenderer::compileDebugShader()
{
    GL_LOG("compileDebugShader called, context_=" << (context_ ? "valid" : "nullptr")
                                                  << ", already compiled=" << static_cast<int>(debugShaderCompiled_));

    if (!context_ || debugShaderCompiled_)
        return;

    GL_LOG("Compiling DEBUG shader...");

    if (!buildDebugShaderProgram())
        return;

    debugProjectionLoc_ = debugShader_->getUniformIDFromName("projection");
    debugColorLoc_ = debugShader_->getUniformIDFromName("color");

    while (glGetError() != GL_NO_ERROR)
    {
    }

    juce::OpenGLExtensionFunctions::glGenVertexArrays(1, &debugVAO_);
    juce::OpenGLExtensionFunctions::glGenBuffers(1, &debugVBO_);

    debugShaderCompiled_ = true;
    GL_LOG("DEBUG SHADER: Compiled, VAO=" << static_cast<int>(debugVAO_) << ", VBO=" << static_cast<int>(debugVBO_));
}

// renderOpenGL() and renderDebugRect() are in WaveformGLRendererPainting.cpp

void WaveformGLRenderer::openGLContextClosing()
{
    // Guard against multiple cleanup calls (e.g., callback + destructor)
    bool expected = false;
    if (!cleanupPerformed_.compare_exchange_strong(expected, true))
    {
        DBG("WaveformGLRenderer: Cleanup already performed, skipping");
        return;
    }

    DBG("WaveformGLRenderer: OpenGL context closing");
    contextReady_.store(false);
    engineReady_.store(false);
    glMajor_.store(0);
    glMinor_.store(0);
    coreProfile_.store(false);

    // Shutdown render engine first (it has its own resources)
    {
        const juce::ScopedWriteLock lock(engineLock_);
        if (renderEngine_)
        {
            renderEngine_->shutdown();
            renderEngine_.reset();
            DBG("WaveformGLRenderer: RenderEngine shutdown complete");
        }
    }

    // Release debug shader resources
    if (context_ != nullptr)
    {
        if (debugVBO_ != 0)
        {
            juce::OpenGLExtensionFunctions::glDeleteBuffers(1, &debugVBO_);
            debugVBO_ = 0;
        }

        if (debugVAO_ != 0)
        {
            juce::OpenGLExtensionFunctions::glDeleteVertexArrays(1, &debugVAO_);
            debugVAO_ = 0;
        }
    }
    debugShader_.reset();
    debugShaderCompiled_ = false;

    // Release all shader resources (context is still active at this point)
    // Shaders are now managed by RenderEngine, which is already shut down above.
    shadersCompiled_ = false;
}

void WaveformGLRenderer::registerWaveform(int id)
{
    const juce::SpinLock::ScopedLockType lock(dataLock_);
    if (!waveforms_.contains(id))
    {
        WaveformRenderData data;
        data.id = id;
        waveforms_[id] = data;
        DBG("WaveformGLRenderer: Registered waveform " << id);
    }
}

void WaveformGLRenderer::unregisterWaveform(int id)
{
    const juce::SpinLock::ScopedLockType lock(dataLock_);
    waveforms_.erase(id);
    DBG("WaveformGLRenderer: Unregistered waveform " << id);
}

void WaveformGLRenderer::updateWaveform(const WaveformRenderData& data)
{
    const juce::SpinLock::ScopedLockType lock(dataLock_);
    waveforms_[data.id] = data;
}

void WaveformGLRenderer::setBackgroundColour(juce::Colour colour)
{
    backgroundColour_ = colour;
    // Forward into the RenderEngine so the scene FBO clears to the themed
    // background each frame.  That FBO is what ultimately gets blitted to the
    // visible framebuffer — if we only stored the colour locally it would only
    // affect the fallback clear in the no-engine branch.
    const juce::ScopedReadLock lock(engineLock_);
    if (renderEngine_)
        renderEngine_->setBackgroundColour(colour);
}

int WaveformGLRenderer::getWaveformCount() const
{
    const juce::SpinLock::ScopedLockType lock(dataLock_);
    return static_cast<int>(waveforms_.size());
}

void WaveformGLRenderer::clearAllWaveforms()
{
    const juce::SpinLock::ScopedLockType lock(dataLock_);
    waveforms_.clear();
    DBG("WaveformGLRenderer: Cleared all waveforms");
}

} // namespace multiscoper

#endif // MULTISCOPER_ENABLE_OPENGL
