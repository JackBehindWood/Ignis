#pragma once

#include "Ignis/Rendering/Renderer.h"
#include "Ignis/Rendering/RenderSystem.h"

namespace IgnisTests
{

inline void init_log()
{
    static const bool s_ready = []
    {
        Ignis::Log::init(false);
        return true;
    }();
    static_cast<void>(s_ready);
}

// A headless Metal device, shared by every test that needs one.
inline void init_gpu()
{
    static const bool s_ready = []
    {
        init_log();
        Ignis::RenderSystem::init(Ignis::GRIRenderAPI::Metal);
        return true;
    }();
    static_cast<void>(s_ready);
}

// The renderer with the engine's own shaders and system pipelines.
inline void init_renderer()
{
    static const bool s_ready = []
    {
        init_gpu();
        Ignis::RendererConfig config;
        config.engine_shaders = IG_ENGINE_SHADERS_DIR;
        Ignis::Renderer::init(config);
        return true;
    }();
    static_cast<void>(s_ready);
}

inline Ignis::Path make_temp_dir(const char* name)
{
    const Ignis::Path dir = Ignis::Filesystem::temp_directory_path() / "ignis_tests" / name;
    Ignis::Filesystem::remove_all(dir);
    Ignis::Filesystem::create_directories(dir);
    return dir;
}

} // namespace IgnisTests
