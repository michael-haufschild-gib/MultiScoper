/*
    MultiScoper - GPU rendering status snapshot
*/

#pragma once

namespace multiscoper
{

/// What the GPU path is actually doing (all-false when OpenGL is disabled or detached).
struct GpuStatus
{
    bool contextReady = false; // The GL context exists and the renderer received it
    bool engineReady = false;  // Shaders compiled and the render engine is drawing
    int glMajor = 0;           // API version of the live context (0 while detached)
    int glMinor = 0;
    bool coreProfile = false;
};

} // namespace multiscoper
