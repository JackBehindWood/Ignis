#pragma once

#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

#include <unistd.h>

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
inline Ignis::Path make_temp_dir(const char* name)
{
    const Ignis::Path dir = Ignis::Filesystem::temp_directory_path() / "ignis_tests" / name;
    Ignis::Filesystem::remove_all(dir);
    Ignis::Filesystem::create_directories(dir);
    return dir;
}

inline void init_gpu()
{
    static const bool s_ready = []
    {
        init_log();
        // Test binaries run in parallel processes, so each needs its own cache.
        static const struct ScratchCache
        {
            // IG_SHADER_DUMP names a folder that keeps what was compiled, for comparing builds.
            const char* dump = std::getenv("IG_SHADER_DUMP");
            Ignis::Path dir =
                dump ? Ignis::Path(dump) : make_temp_dir(("shader_cache_" + std::to_string(getpid())).c_str());
            ~ScratchCache()
            {
                if (!dump)
                {
                    Ignis::Filesystem::remove_all(dir);
                }
            }
        } s_cache;
        Ignis::ShaderCache::get().set_engine_cache_root(s_cache.dir);
        Ignis::ShaderCache::get().set_cache_root(s_cache.dir);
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

} // namespace IgnisTests
