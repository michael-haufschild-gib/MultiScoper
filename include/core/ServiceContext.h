/*
    MultiScoper - Service Context
    Aggregates core services for dependency injection
*/

#pragma once

namespace multiscoper
{

class IInstanceRegistry;
class IThemeService;
class ShaderRegistry;
class PresetManager;
class FramePacer;

struct ServiceContext
{
    IInstanceRegistry& instanceRegistry;
    IThemeService& themeService;
    ShaderRegistry& shaderRegistry;
    PresetManager& presetManager;
    FramePacer& framePacer;
};

} // namespace multiscoper
