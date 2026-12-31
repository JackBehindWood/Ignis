#pragma once

#include "Ignis/Rendering/RayTracing/RayScene.h"
#include "Ignis/Rendering/GRI/GRIDefinitions.h"
#include "Ignis/Settings/EngineSettings.h"
#include "Ignis/Math/Math.h"
#include "Ignis/Rendering/Lighting/LightData.h"
#include "Ignis/Rendering/GRI/GRICommandList.h"
#include "Ignis/Rendering/Resources/RenderResourceCache.h"
#include "Ignis/Rendering/Resources/MaterialFactory.h"
#include "Ignis/Rendering/Core/FrameUniformAllocator.h"
#include "Ignis/Rendering/Resources/GlobalEngineCache.h"
#include "Ignis/Rendering/Modules/ModuleRegistry.h"

namespace Ignis
{
class GRIViewport;
class ShaderBinder;

struct RendererConfig
{
    GRIPixelFormat render_target_format = GRIPixelFormat::BGRA8Unorm;
    GRIPixelFormat depth_format         = GRIPixelFormat::Depth32Float;
    // The HDR scene targets and every pipeline that draws into them; fixed at init.
    uint32_t    msaa_samples        = RenderSettings{}.msaa_samples;
    ShadingPath shading_path        = RenderSettings{}.shading_path;
    uint32_t    uniform_buffer_size = 4 * 1024 * 1024;
    Path        engine_shaders;
};
class Renderer
{
public:
    static void init(const RendererConfig& config = {});
    static void shutdown();
    // 1, 2 or 4. Cached materials are dropped, so their owners build them again.
    static void set_msaa_samples(uint32_t samples);
    // As set_msaa_samples, and like it only between frames. Deferred draws single sampled.
    static void                  set_shading_path(ShadingPath path);
    static const ModuleRegistry& get_modules()
    {
        return s_modules;
    }
    // A module beyond the default ones, as a plugin adds it. Like the shading path: only between frames.
    template <RenderModuleType T>
    static RenderModuleId add_module()
    {
        const RenderModuleId id = s_modules.add<T>();
        modules_changed();
        return id;
    }
    static void remove_module(RenderModuleId id);
    // Like the shading path: only between frames, and every pipeline is built again.
    static void set_module_enabled(RenderModuleId id, bool enabled);
    // Every module is on but these; names nothing is registered under are ignored.
    static void set_disabled_modules(const Vector<String>& names);
    // Changes whenever the path or sample count does, so views drop what they accumulated.
    static uint32_t get_pipeline_generation()
    {
        return s_generation;
    }
    static uint32_t get_scene_samples();

    static void begin_frame(GRIViewport* viewport);
    // What scene geometry and the sky draw into: the multisampled HDR targets.
    static RenderTargetLayout get_scene_layout()
    {
        return RenderTargetLayout::single(GRIPixelFormat::RGBA16Float, s_config.depth_format, get_scene_samples());
    }
    // Scene colour, then albedo and metallic, normal and roughness, occlusion.
    static RenderTargetLayout get_gbuffer_layout()
    {
        RenderTargetLayout layout = RenderTargetLayout::single(GRIPixelFormat::RGBA16Float, s_config.depth_format);
        layout.colors[1]          = GRIPixelFormat::RGBA8Unorm_sRGB;
        layout.colors[2]          = GRIPixelFormat::RGB10A2Unorm;
        layout.colors[3]          = GRIPixelFormat::R8Unorm;
        layout.num_colors         = 4;
        return layout;
    }
    // Holds a replaced buffer until the next frame: recorded commands keep raw pointers until submit.
    static void retire(GRIBufferPtr buffer)
    {
        s_retired.push_back(std::move(buffer));
    }
    static void end_frame();

    // Binds the IBL textures at their pixel slots, with black stand-ins until an environment is baked.
    // An empty environment binds black: nothing lights the scene.
    static void bind_ibl(ShaderBinder& binder, const EnvironmentMaps& environment);
    // What each module binds where none of its work is published.
    static void bind_neutrals(ShaderBinder& binder);
    // For a blended surface, whose pixel holds the screen data of what lies behind it.
    static void bind_unseen(ShaderBinder& binder);
    // Fills the pixels at the far plane. `encoded` targets are LDR and take the tonemapped result.
    static void draw_sky(GRICommandListBase& cmd_list, FrameUniformAllocator& uniforms,
                         const EnvironmentMaps& environment, const SkyCamera& camera, bool encoded);
    // Draws a lat-long view of one mip of an environment cube into an RGBA8 target.
    static void draw_environment_preview(GRICommandListBase& cmd_list, FrameUniformAllocator& uniforms,
                                         GRITexture2D* cube, float mip, float exposure);
    static FrameUniformAllocator& get_frame_allocator()
    {
        return s_frame_alloc;
    }

    // For materials without their own parameter buffer whose shader still reads one.
    static GRIBuffer* get_default_material_params()
    {
        return s_default_material_params.get();
    }

    static GRITexture2D* get_black_texture()
    {
        return s_black_texture.get();
    }
    static GRITexture2D* get_black_volume()
    {
        return s_black_volume.get();
    }

    // Evict a cached GPU resource by opaque cache key (derived from AssetID by the caller).
    static void evict(uint64_t key);

    // Recompiles every loaded variant of a source and rebuilds the pipelines using it. On failure the old
    // shader and pipelines stay. Main thread, outside of rendering.
    static bool recompile_shader(const Path& source_path);

    // Invalidate all PSO cache entries (call when any shader is reloaded).
    static void clear_pipeline_cache();

    static RayScene& get_ray_scene()
    {
        return s_ray_scene;
    }

    static RenderResourceCache& get_resource_cache()
    {
        return s_resource_cache;
    }
    static MaterialFactory& get_material_factory()
    {
        return s_material_factory;
    }
    static GlobalEngineCache& get_global_cache()
    {
        return s_global_cache;
    }
    static const RendererConfig& get_config()
    {
        return s_config;
    }

private:
    static void warmup_system_shaders(const Path& engine_shaders_root);
    // Every scene pipeline depends on the sample count and the path.
    static void rebuild_scene_pipelines();
    static void compose_shaders();
    static void modules_changed();

    inline static RendererConfig        s_config;
    inline static ModuleRegistry        s_modules;
    inline static uint32_t              s_generation = 0;
    inline static Vector<GRIBufferPtr>  s_retired;
    inline static RenderResourceCache   s_resource_cache;
    inline static RayScene              s_ray_scene;
    inline static MaterialFactory       s_material_factory;
    inline static FrameUniformAllocator s_frame_alloc;
    inline static GlobalEngineCache     s_global_cache;
    inline static GRITexture2DPtr       s_black_cube;
    inline static GRITexture2DPtr       s_black_texture;
    inline static GRITexture2DPtr       s_no_shadow;
    inline static GRITexture2DPtr       s_black_volume;
    inline static GRITexture2DPtr       s_ltc_matrix;
    inline static GRITexture2DPtr       s_ltc_amplitude;
    inline static GRIBufferPtr          s_default_material_params;
};
} // namespace Ignis
