#pragma once

#include "Ignis/Rendering/GRI/GRIDefinitions.h"
#include "Ignis/Settings/EngineSettings.h"
#include "Ignis/Math/Math.h"
#include "Ignis/Rendering/GRI/GRICommandList.h"
#include "Ignis/Rendering/Resources/RenderResourceCache.h"
#include "Ignis/Rendering/Resources/MaterialFactory.h"
#include "Ignis/Rendering/Core/FrameUniformAllocator.h"
#include "Ignis/Rendering/Resources/GlobalEngineCache.h"

namespace Ignis
{
class GRIViewport;

static constexpr uint32_t k_max_directional_lights = 4;
static constexpr uint32_t k_max_point_lights       = 64;
static constexpr uint32_t k_max_spot_lights        = 32;
static constexpr uint32_t k_shadow_cascades        = 4;
static constexpr uint32_t k_max_local_shadows      = 32;

struct GPUDirectionalLight
{
    Math::Vec3f direction;
    float       intensity    = 1.0f;
    Math::Vec3f color        = {1.0f, 1.0f, 1.0f};
    int32_t     shadow_index = -1; // -1: none
};
static_assert(sizeof(GPUDirectionalLight) == 32);

struct GPUPointLight
{
    Math::Vec3f position;
    float       radius       = 10.0f;
    Math::Vec3f color        = {1.0f, 1.0f, 1.0f};
    float       intensity    = 1.0f;
    int32_t     shadow_index = -1;
    float       _pad[3]      = {};
};
static_assert(sizeof(GPUPointLight) == 48);

struct GPUSpotLight
{
    Math::Vec3f position;
    float       radius       = 10.0f;
    Math::Vec3f color        = {1.0f, 1.0f, 1.0f};
    float       intensity    = 1.0f;
    Math::Vec3f direction    = {0.0f, -1.0f, 0.0f};
    float       angle_scale  = 1.0f;
    float       angle_offset = 0.0f;
    int32_t     shadow_index = -1;
    float       _pad[2]      = {};
};
static_assert(sizeof(GPUSpotLight) == 64);

struct GPUShadowView
{
    Math::Mat4f view_projection;
    Math::Vec4f atlas_rect; // offset and size in atlas uv
    Math::Vec4f params;     // x: texel size in world units (per unit distance when y is set)
};
static_assert(sizeof(GPUShadowView) == 96);

struct GPUFrameData
{
    Math::Mat4f         view_projection;
    Math::Vec3f         camera_world_pos;
    float               _pad0 = 0.0f;
    GPUDirectionalLight directional_lights[k_max_directional_lights];
    GPUPointLight       point_lights[k_max_point_lights];
    uint32_t            num_directional_lights = 0;
    uint32_t            num_point_lights       = 0;
    uint32_t            debug_mode             = 0;
    // Set by passes without a tonemap step, so the material shader writes display colours itself.
    uint32_t      encode_output = 0;
    GPUSpotLight  spot_lights[k_max_spot_lights];
    uint32_t      num_spot_lights = 0;
    float         exposure        = 0.0f; // in EV
    uint32_t      sample_count    = 1;
    float         _pad1           = 0.0f;
    float         cascade_ends[4] = {}; // view depth where each cascade stops
    Math::Vec3f   camera_forward;
    uint32_t      num_cascades = 0;
    GPUShadowView shadow_views[k_shadow_cascades + k_max_local_shadows];
};

struct RendererConfig
{
    GRIPixelFormat render_target_format = GRIPixelFormat::BGRA8Unorm;
    GRIPixelFormat depth_format         = GRIPixelFormat::Depth32Float;
    // The HDR scene targets and every pipeline that draws into them; fixed at init.
    uint32_t msaa_samples        = RenderSettings{}.msaa_samples;
    uint32_t uniform_buffer_size = 4 * 1024 * 1024;
    Path     engine_shaders;
};
class Renderer
{
public:
    static void init(const RendererConfig& config = {});
    static void shutdown();
    // 1, 2 or 4. Cached materials are dropped, so their owners build them again.
    static void set_msaa_samples(uint32_t samples);

    static void begin_frame(GRIViewport* viewport);
    // Holds a replaced buffer until the next frame: recorded commands keep raw pointers until submit.
    static void retire(GRIBufferPtr buffer)
    {
        s_retired.push_back(std::move(buffer));
    }
    static void end_frame();

    static void upload_frame_data(const GPUFrameData& data);
    static void bind_frame_data(GRICommandListBase& cmd_list);

    // Binds the IBL textures at their pixel slots, with black stand-ins until an environment is baked.
    // An empty environment binds black: nothing lights the scene.
    static void bind_ibl(GRICommandListBase& cmd_list, const EnvironmentMaps& environment);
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

    // Evict a cached GPU resource by opaque cache key (derived from AssetID by the caller).
    static void evict(uint64_t key);

    // Recompiles every loaded variant of a source and rebuilds the pipelines using it. On failure the old
    // shader and pipelines stay. Main thread, outside of rendering.
    static bool recompile_shader(const Path& source_path);

    // Invalidate all PSO cache entries (call when any shader is reloaded).
    static void clear_pipeline_cache();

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
    static GRITexture2D* get_depth_texture()
    {
        return s_depth_texture;
    }

private:
    static void warmup_system_shaders(const Path& engine_shaders_root);

    inline static RendererConfig                    s_config;
    inline static Vector<GRIBufferPtr>              s_retired;
    inline static GRITexture2D*                     s_depth_texture = nullptr;
    inline static FrameUniformAllocator::Allocation s_frame_data_alloc{};
    inline static RenderResourceCache               s_resource_cache;
    inline static MaterialFactory                   s_material_factory;
    inline static FrameUniformAllocator             s_frame_alloc;
    inline static GlobalEngineCache                 s_global_cache;
    inline static GRITexture2DPtr                   s_black_cube;
    inline static GRITexture2DPtr                   s_black_texture;
    inline static GRITexture2DPtr                   s_no_shadow;
    inline static GRIBufferPtr                      s_default_material_params;
};
} // namespace Ignis
