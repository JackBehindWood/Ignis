#include "igpch.h"
#include "Ignis/Rendering/Lighting/LtcTables.h"
#include "Ignis/Math/MeshVertex.h"
#include "Renderer.h"
#include "Ignis/Rendering/Modules/DefaultModules.h"
#include "Ignis/Rendering/Modules/Contexts.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"

#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Resources/VertexDeclarationRegistry.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

namespace Ignis
{

static constexpr uint32_t k_default_vb_slot = static_cast<uint32_t>(DefaultBindings::VertexBuffer);

static void register_builtin_vertex_layouts()
{
    if (VertexDeclarationRegistry::get().find("standard_mesh"))
    {
        return;
    }
    auto vd          = create_shared<GRIVertexDeclaration>();
    vd->num_elements = 4;
    vd->elements[0]  = {GRIVertexElementSemantic::Position, GRIVertexElementFormat::Float3, 0, k_default_vb_slot};
    vd->elements[1]  = {GRIVertexElementSemantic::Normal, GRIVertexElementFormat::Float3, 12, k_default_vb_slot};
    vd->elements[2]  = {GRIVertexElementSemantic::TexCoord, GRIVertexElementFormat::Float2, 24, k_default_vb_slot};
    vd->elements[3]  = {GRIVertexElementSemantic::Tangent, GRIVertexElementFormat::Float4, 32, k_default_vb_slot};
    vd->num_bindings = 1;
    vd->bindings[0]  = {k_default_vb_slot, sizeof(MeshVertex)};
    VertexDeclarationRegistry::get().register_layout("standard_mesh", std::move(vd));
}

void Renderer::init(const RendererConfig& config)
{
    s_config = config;
    s_frame_alloc.init(config.uniform_buffer_size);
    register_builtin_vertex_layouts();
    if (s_modules.order().empty())
    {
        register_default_modules(s_modules);
    }
    if (!config.engine_shaders.empty())
    {
        ShaderCache::get().set_engine_include_dir(config.engine_shaders / "include");
        ShaderCache::get().add_engine_source_dir(config.engine_shaders);
        compose_shaders();
        warmup_system_shaders(config.engine_shaders);
    }
}

void Renderer::set_msaa_samples(uint32_t samples)
{
    samples = samples >= 4 ? 4u : (samples >= 2 ? 2u : 1u);
    if (samples == s_config.msaa_samples)
    {
        return;
    }
    const uint32_t before = get_scene_samples();
    s_config.msaa_samples = samples;
    if (get_scene_samples() != before)
    {
        rebuild_scene_pipelines();
    }
}

void Renderer::set_shading_path(ShadingPath path)
{
    if (path == s_config.shading_path)
    {
        return;
    }
    s_config.shading_path = path;
    rebuild_scene_pipelines();
}

void Renderer::set_module_enabled(RenderModuleId id, bool enabled)
{
    if (s_modules.is_enabled(id) == enabled)
    {
        return;
    }
    s_modules.set_enabled(id, enabled);
    compose_shaders();
    rebuild_scene_pipelines();
}

void Renderer::compose_shaders()
{
    ShaderCache::get().set_composition(s_modules.composition(s_config.engine_shaders));
}

void Renderer::rebuild_scene_pipelines()
{
    ++s_generation;
    s_resource_cache.clear_materials();
    if (!s_config.engine_shaders.empty())
    {
        warmup_system_shaders(s_config.engine_shaders);
    }
}

void Renderer::warmup_system_shaders(const Path& engine_shaders_root)
{
    const uint32_t      samples = get_scene_samples();
    SharedPtr<Material> sky_materials[2];
    for (const bool encoded : {false, true})
    {
        ShaderCompilerOptions sky_opts;
        sky_opts.defines               = {{"IG_ENCODE", encoded ? "1" : "0"}};
        SharedPtr<RenderShader> sky_vs = ShaderCache::get().get_or_compile(engine_shaders_root / "sky" / "sky.hlsl",
                                                                           GRIShaderStage::Vertex, sky_opts);
        SharedPtr<RenderShader> sky_ps = ShaderCache::get().get_or_compile(engine_shaders_root / "sky" / "sky.hlsl",
                                                                           GRIShaderStage::Pixel, sky_opts);
        if (sky_vs && sky_ps)
        {
            GRIDepthStencilDesc ds;
            ds.depth_test          = true;
            ds.depth_write         = false;
            ds.depth_func          = GRICompareFunc::GreaterEqual;
            sky_materials[encoded] = s_material_factory.get_or_create(
                sky_vs, sky_ps, "",
                encoded ? RenderTargetLayout::single(GRIPixelFormat::RGBA8Unorm, GRIPixelFormat::Depth32Float)
                        : get_scene_layout(),
                ds, {}, {});
        }
    }
    s_global_cache.set_sky_materials(std::move(sky_materials[0]), std::move(sky_materials[1]));

    const Path              preview = engine_shaders_root / "ibl" / "preview.hlsl";
    SharedPtr<RenderShader> preview_vs =
        ShaderCache::get().get_or_compile(preview, GRIShaderStage::Vertex, ShaderCompilerOptions{});
    SharedPtr<RenderShader> preview_ps =
        ShaderCache::get().get_or_compile(preview, GRIShaderStage::Pixel, ShaderCompilerOptions{});
    if (preview_vs && preview_ps)
    {
        GRIDepthStencilDesc ds;
        ds.depth_test  = false;
        ds.depth_write = false;
        s_global_cache.set_preview_material(s_material_factory.get_or_create(
            preview_vs, preview_ps, "", RenderTargetLayout::single(GRIPixelFormat::RGBA8Unorm, GRIPixelFormat::Unknown),
            ds, {}, {}));
    }

    s_global_cache.set_error_shaders(
        ShaderCache::get().get_or_compile(engine_shaders_root / "geometry" / "error.hlsl", GRIShaderStage::Vertex),
        ShaderCache::get().get_or_compile(engine_shaders_root / "geometry" / "error.hlsl", GRIShaderStage::Pixel));

    ShaderCompilerOptions pbr_opaque_opts;
    pbr_opaque_opts.defines = {{"IG_MASKED", "0"}};
    ShaderCompilerOptions pbr_masked_opts;
    pbr_masked_opts.defines = {{"IG_MASKED", "1"}};

    SharedPtr<RenderShader> pbr_vs = ShaderCache::get().get_or_compile(engine_shaders_root / "geometry" / "pbr.hlsl",
                                                                       GRIShaderStage::Vertex, pbr_opaque_opts);
    SharedPtr<RenderShader> pbr_ps = ShaderCache::get().get_or_compile(engine_shaders_root / "geometry" / "pbr.hlsl",
                                                                       GRIShaderStage::Pixel, pbr_opaque_opts);
    SharedPtr<RenderShader> pbr_ps_masked = ShaderCache::get().get_or_compile(
        engine_shaders_root / "geometry" / "pbr.hlsl", GRIShaderStage::Pixel, pbr_masked_opts);
    ShaderCompilerOptions pbr_depth_opts;
    pbr_depth_opts.defines               = {{"IG_MASKED", "1"}, {"IG_DEPTH_ONLY", "1"}};
    SharedPtr<RenderShader> pbr_depth_ps = ShaderCache::get().get_or_compile(
        engine_shaders_root / "geometry" / "pbr.hlsl", GRIShaderStage::Pixel, pbr_depth_opts);
    ShaderCompilerOptions gbuffer_opts;
    gbuffer_opts.defines               = {{"IG_MASKED", "0"}, {"IG_GBUFFER", "1"}};
    SharedPtr<RenderShader> gbuffer_ps = ShaderCache::get().get_or_compile(
        engine_shaders_root / "geometry" / "pbr.hlsl", GRIShaderStage::Pixel, gbuffer_opts);
    gbuffer_opts.defines                      = {{"IG_MASKED", "1"}, {"IG_GBUFFER", "1"}};
    SharedPtr<RenderShader> gbuffer_ps_masked = ShaderCache::get().get_or_compile(
        engine_shaders_root / "geometry" / "pbr.hlsl", GRIShaderStage::Pixel, gbuffer_opts);
    s_global_cache.set_gbuffer_shaders(std::move(gbuffer_ps), std::move(gbuffer_ps_masked));

    ShaderCompilerOptions prepass_opts;
    prepass_opts.defines               = {{"IG_MASKED", "0"}, {"IG_PREPASS", "1"}};
    SharedPtr<RenderShader> prepass_ps = ShaderCache::get().get_or_compile(
        engine_shaders_root / "geometry" / "pbr.hlsl", GRIShaderStage::Pixel, prepass_opts);
    prepass_opts.defines                      = {{"IG_MASKED", "1"}, {"IG_PREPASS", "1"}};
    SharedPtr<RenderShader> prepass_ps_masked = ShaderCache::get().get_or_compile(
        engine_shaders_root / "geometry" / "pbr.hlsl", GRIShaderStage::Pixel, prepass_opts);
    s_global_cache.set_prepass_shaders(std::move(prepass_ps), std::move(prepass_ps_masked));

    const Path motion = engine_shaders_root / "geometry" / "motion.hlsl";
    for (uint32_t variant = 0; variant < 3; ++variant)
    {
        ShaderCompilerOptions opts;
        opts.defines = {{"IG_MASKED", variant == 1 ? "1" : "0"}, {"IG_BLENDED", variant == 2 ? "1" : "0"}};
        s_global_cache.set_motion_shaders(variant,
                                          ShaderCache::get().get_or_compile(motion, GRIShaderStage::Vertex, opts),
                                          ShaderCache::get().get_or_compile(motion, GRIShaderStage::Pixel, opts));
    }

    {
        const Path              clear = engine_shaders_root / "post" / "shadow_clear.hlsl";
        SharedPtr<RenderShader> vs    = ShaderCache::get().get_or_compile(clear, GRIShaderStage::Vertex, {});
        for (const bool cascade : {false, true})
        {
            GRIDepthStencilDesc ds;
            ds.depth_func = GRICompareFunc::Always;
            GRIRasterDesc raster;
            raster.cull_mode            = GRICullMode::None;
            const GRIPixelFormat format = cascade ? GRIPixelFormat::Depth16Unorm : GRIPixelFormat::Depth32Float;
            if (vs)
            {
                s_global_cache.set_shadow_clear_material(
                    cascade,
                    s_material_factory.get_or_create(
                        vs, nullptr, "", RenderTargetLayout::single(GRIPixelFormat::Unknown, format), ds, raster, {}));
            }
        }
    }

    for (uint32_t farthest = 0; farthest < 2 && samples > 1; ++farthest)
    {
        ShaderCompilerOptions opts;
        opts.defines = {{"IG_SAMPLES", std::to_string(samples)}, {"IG_FARTHEST", std::to_string(farthest)}};
        const Path              resolve    = engine_shaders_root / "post" / "depth_resolve.hlsl";
        SharedPtr<RenderShader> resolve_vs = ShaderCache::get().get_or_compile(resolve, GRIShaderStage::Vertex, opts);
        SharedPtr<RenderShader> resolve_ps = ShaderCache::get().get_or_compile(resolve, GRIShaderStage::Pixel, opts);
        if (resolve_vs && resolve_ps)
        {
            GRIDepthStencilDesc ds;
            ds.depth_func = GRICompareFunc::Always;
            GRIRasterDesc raster;
            raster.cull_mode = GRICullMode::None;
            s_global_cache.set_depth_resolve_material(
                farthest != 0,
                s_material_factory.get_or_create(
                    resolve_vs, resolve_ps, "",
                    RenderTargetLayout::single(GRIPixelFormat::Unknown, GRIPixelFormat::Depth32Float), ds, raster, {}));
        }
    }

    {
        ShaderCompilerOptions opts;
        opts.defines                      = {{"IG_SAMPLES", std::to_string(samples > 1 ? samples : 4)}};
        const Path              inputs    = engine_shaders_root / "screen" / "inputs.hlsl";
        SharedPtr<RenderShader> inputs_vs = ShaderCache::get().get_or_compile(inputs, GRIShaderStage::Vertex, opts);
        SharedPtr<RenderShader> inputs_ps = ShaderCache::get().get_or_compile(inputs, GRIShaderStage::Pixel, opts);
        if (samples > 1 && inputs_vs && inputs_ps)
        {
            GRIDepthStencilDesc ds;
            ds.depth_func = GRICompareFunc::Always;
            GRIRasterDesc raster;
            raster.cull_mode = GRICullMode::None;
            s_global_cache.set_screen_inputs_material(s_material_factory.get_or_create(
                inputs_vs, inputs_ps, "",
                RenderTargetLayout::single(GRIPixelFormat::RGB10A2Unorm, GRIPixelFormat::Depth32Float), ds, raster,
                {}));
        }
    }

    const auto fullscreen = [&](const Path& source, const ShaderCompilerOptions& opts,
                                const RenderTargetLayout& targets) -> SharedPtr<Material>
    {
        SharedPtr<RenderShader> vs = ShaderCache::get().get_or_compile(source, GRIShaderStage::Vertex, opts);
        SharedPtr<RenderShader> ps = ShaderCache::get().get_or_compile(source, GRIShaderStage::Pixel, opts);
        if (!vs || !ps)
        {
            return nullptr;
        }
        GRIDepthStencilDesc ds;
        ds.depth_test  = false;
        ds.depth_write = false;
        GRIRasterDesc raster;
        raster.cull_mode = GRICullMode::None;
        return s_material_factory.get_or_create(vs, ps, "", targets, ds, raster, {});
    };
    if (samples > 1)
    {
        ShaderCompilerOptions opts;
        opts.defines = {{"IG_SAMPLES", std::to_string(samples)}};
        s_global_cache.set_colour_resolve_material(
            fullscreen(engine_shaders_root / "post" / "colour_resolve.hlsl", opts,
                       RenderTargetLayout::single(GRIPixelFormat::RGBA16Float, GRIPixelFormat::Unknown)));
    }
    for (uint32_t debug_view = 0; debug_view < 3; ++debug_view)
    {
        RenderTargetLayout targets = RenderTargetLayout::single(GRIPixelFormat::RGBA16Float, GRIPixelFormat::Unknown);
        targets.colors[1]          = GRIPixelFormat::R16Float;
        targets.colors[2]          = debug_view != 0 ? GRIPixelFormat::RGBA16Float : GRIPixelFormat::Unknown;
        targets.num_colors         = debug_view != 0 ? 3 : 2;
        ShaderCompilerOptions opts;
        opts.defines = {{"IG_DEBUG_VIEW", std::to_string(debug_view)}};
        s_global_cache.set_temporal_material(debug_view,
                                             fullscreen(engine_shaders_root / "post" / "temporal.hlsl", opts, targets));
    }
    {
        Array<__fp16, 8 * 4> texels{};
        for (uint32_t i = 0; i < 8; ++i)
        {
            texels[i * 4 + 0] = static_cast<__fp16>(i & 1);
            texels[i * 4 + 1] = static_cast<__fp16>((i >> 1) & 1);
            texels[i * 4 + 2] = static_cast<__fp16>((i >> 2) & 1);
        }
        GRITexture2DDesc desc;
        desc.width             = 2;
        desc.height            = 2;
        desc.depth             = 2;
        desc.format            = GRIPixelFormat::RGBA16Float;
        desc.initial_data      = texels.data();
        desc.initial_data_size = sizeof(texels);
        s_global_cache.set_identity_lut(RenderSystem::get_gri()->create_texture2d(desc));
    }
    for (const bool up : {false, true})
    {
        ShaderCompilerOptions opts;
        opts.defines = {{"IG_UP", up ? "1" : "0"}};
        s_global_cache.set_bloom_material(
            up, fullscreen(engine_shaders_root / "post" / "bloom.hlsl", opts,
                           RenderTargetLayout::single(GRIPixelFormat::RGBA16Float, GRIPixelFormat::Unknown)));
    }
    for (const bool passthrough : {false, true})
    {
        ShaderCompilerOptions opts;
        opts.defines       = {{"IG_PASSTHROUGH", passthrough ? "1" : "0"}, {"IG_LINEAR_OUT", "0"}};
        const Path develop = engine_shaders_root / "post" / "develop.hlsl";
        s_global_cache.set_develop_material(
            passthrough, false,
            fullscreen(develop, opts, RenderTargetLayout::single(GRIPixelFormat::BGRA8Unorm, GRIPixelFormat::Unknown)));
        opts.defines = {{"IG_PASSTHROUGH", passthrough ? "1" : "0"}, {"IG_LINEAR_OUT", "1"}};
        s_global_cache.set_develop_material(
            passthrough, true,
            fullscreen(develop, opts,
                       RenderTargetLayout::single(GRIPixelFormat::RGBA16Float, GRIPixelFormat::Unknown)));
        opts.defines = {{"IG_PASSTHROUGH", passthrough ? "1" : "0"}};
        s_global_cache.set_output_material(
            passthrough, fullscreen(engine_shaders_root / "post" / "output.hlsl", opts,
                                    RenderTargetLayout::single(GRIPixelFormat::BGRA8Unorm, GRIPixelFormat::Unknown)));
    }

    const Path              deferred    = engine_shaders_root / "lighting" / "deferred.hlsl";
    SharedPtr<RenderShader> deferred_vs = ShaderCache::get().get_or_compile(deferred, GRIShaderStage::Vertex);
    SharedPtr<RenderShader> deferred_ps = ShaderCache::get().get_or_compile(deferred, GRIShaderStage::Pixel);
    if (deferred_vs && deferred_ps)
    {
        GRIDepthStencilDesc ds;
        ds.depth_test  = false;
        ds.depth_write = false;
        GRIRasterDesc raster;
        raster.cull_mode = GRICullMode::None;
        GRIBlendDesc add;
        add.enable     = true;
        add.src_factor = GRIBlendFactor::One;
        add.dst_factor = GRIBlendFactor::One;
        add.src_alpha  = GRIBlendFactor::Zero;
        add.dst_alpha  = GRIBlendFactor::One;
        s_global_cache.set_deferred_lighting_material(s_material_factory.get_or_create(
            deferred_vs, deferred_ps, "",
            RenderTargetLayout::single(GRIPixelFormat::RGBA16Float, GRIPixelFormat::Unknown), ds, raster, add));
    }

    if (pbr_vs && pbr_ps)
    {
        GRIShader* pbr_ps_raw = pbr_ps->get_shader();
        s_global_cache.set_pbr_shaders(std::move(pbr_vs), std::move(pbr_ps), std::move(pbr_ps_masked),
                                       std::move(pbr_depth_ps));
        RenderSystem::get_gri()->init_bindless_array(pbr_ps_raw);

        struct TexDef
        {
            const uint8_t* data;
            const char*    name;
        };
        static constexpr uint8_t k_white[4]  = {0xFF, 0xFF, 0xFF, 0xFF};
        static constexpr uint8_t k_normal[4] = {0x80, 0x80, 0xFF, 0xFF};
        static constexpr uint8_t k_black[4]  = {0x00, 0x00, 0x00, 0xFF};
        static constexpr uint8_t k_gray[4]   = {0x80, 0x80, 0x80, 0xFF};
        const uint8_t*           defs[4]     = {k_white, k_normal, k_black, k_gray};
        uint32_t                 indices[4]  = {};
        for (int i = 0; i < 4; ++i)
        {
            GRITexture2DDesc td;
            td.width             = 1;
            td.height            = 1;
            td.format            = GRIPixelFormat::RGBA8Unorm;
            td.initial_data      = defs[i];
            td.initial_data_size = 4;
            GRITexture2DPtr gri  = RenderSystem::get_gri()->create_texture2d(td);
            IG_CORE_ASSERT(gri, "Renderer: failed to create default texture");
            indices[i] = RenderSystem::get_gri()->register_bindless_texture(std::move(gri));
        }
        s_global_cache.set_default_texture_indices(indices[0], indices[1], indices[2], indices[3]);

        PBRMaterialParams default_params{};
        default_params.albedo_tex    = indices[0];
        default_params.normal_tex    = indices[1];
        default_params.metallic_tex  = indices[0];
        default_params.roughness_tex = indices[0];
        default_params.ao_tex        = indices[0];
        default_params.emissive_tex  = indices[2];
        GRIBufferDesc params_desc;
        params_desc.size          = sizeof(PBRMaterialParams);
        params_desc.usage         = GRIBufferUsage::UniformBuffer;
        s_default_material_params = RenderSystem::get_gri()->create_buffer(params_desc, &default_params);
    }

    static constexpr uint8_t k_black_faces[6 * 4] = {};

    GRITexture2DDesc black_desc;
    black_desc.width             = 1;
    black_desc.height            = 1;
    black_desc.format            = GRIPixelFormat::RGBA8Unorm;
    black_desc.initial_data      = k_black_faces;
    black_desc.initial_data_size = 4;
    s_black_texture              = RenderSystem::get_gri()->create_texture2d(black_desc);

    // Stands in for the shadow atlases; no light points into it.
    GRITexture2DDesc shadow_desc;
    shadow_desc.width  = 1;
    shadow_desc.height = 1;
    shadow_desc.format = GRIPixelFormat::Depth32Float;
    s_no_shadow        = RenderSystem::get_gri()->create_texture2d(shadow_desc);

    // Stands in for a volume; nothing reads it, but the binding has to be three dimensional.
    static constexpr uint32_t k_black_volume[2] = {0, 0};
    GRITexture2DDesc          volume_desc       = black_desc;
    volume_desc.depth                           = 2;
    volume_desc.initial_data                    = k_black_volume;
    volume_desc.initial_data_size               = sizeof(k_black_volume);
    s_black_volume                              = RenderSystem::get_gri()->create_texture2d(volume_desc);

    const auto ltc_table = [](const uint16_t* texels)
    {
        GRITexture2DDesc desc;
        desc.width             = k_ltc_size;
        desc.height            = k_ltc_size;
        desc.format            = GRIPixelFormat::RGBA16Float;
        desc.initial_data      = reinterpret_cast<const uint8_t*>(texels);
        desc.initial_data_size = k_ltc_size * k_ltc_size * 4 * sizeof(uint16_t);
        return RenderSystem::get_gri()->create_texture2d(desc);
    };
    s_ltc_matrix    = ltc_table(k_ltc_matrix);
    s_ltc_amplitude = ltc_table(k_ltc_amplitude);

    black_desc.is_cubemap        = true;
    black_desc.initial_data_size = sizeof(k_black_faces);
    s_black_cube                 = RenderSystem::get_gri()->create_cubemap(black_desc);

    const auto compute = [&](const char* file, const char* entry = "CSMain") -> SharedPtr<ComputePipelineEntry>
    {
        ShaderCompilerOptions opts;
        opts.stages[0] = {GRIShaderStage::Compute, entry};
        opts.count     = 1;
        SharedPtr<RenderShader> shader =
            ShaderCache::get().get_or_compile(engine_shaders_root / file, GRIShaderStage::Compute, opts);
        return shader ? s_material_factory.get_or_create_compute(shader) : nullptr;
    };
    AtmospherePipelines atmosphere;
    atmosphere.transmittance = compute("sky/transmittance.hlsl");
    atmosphere.multiscatter  = compute("sky/multiscatter.hlsl");
    atmosphere.sky_view      = compute("sky/sky_view.hlsl");
    atmosphere.capture       = compute("sky/capture.hlsl");
    atmosphere.downsample    = compute("sky/downsample.hlsl");
    atmosphere.irradiance    = compute("ibl/irradiance.hlsl");
    atmosphere.prefilter     = compute("ibl/prefilter.hlsl", "CSPrefilter");
    atmosphere.aerial        = compute("sky/aerial.hlsl");

    const Path              air_sky = engine_shaders_root / "sky" / "atmosphere_sky.hlsl";
    ShaderCompilerOptions   air_opts;
    SharedPtr<RenderShader> air_vs = ShaderCache::get().get_or_compile(air_sky, GRIShaderStage::Vertex, air_opts);
    SharedPtr<RenderShader> air_ps = ShaderCache::get().get_or_compile(air_sky, GRIShaderStage::Pixel, air_opts);
    if (air_vs && air_ps)
    {
        GRIDepthStencilDesc ds;
        ds.depth_test  = true;
        ds.depth_write = false;
        ds.depth_func  = GRICompareFunc::GreaterEqual;
        atmosphere.sky = s_material_factory.get_or_create(air_vs, air_ps, "", get_scene_layout(), ds, {}, {});
    }
    s_global_cache.set_atmosphere_pipelines(std::move(atmosphere));
    s_global_cache.set_fog_pipelines({compute("fog/inject.hlsl"), compute("fog/integrate.hlsl")});

    s_global_cache.set_pyramid_pipelines(
        {compute("screen/pyramid.hlsl", "CSDepthBase"), compute("screen/pyramid.hlsl", "CSDepthDown"),
         compute("screen/pyramid.hlsl", "CSColourBase"), compute("screen/pyramid.hlsl", "CSColourDown")});
    s_global_cache.set_ambient_pipelines(
        {compute("screen/ambient.hlsl", "CSAmbientMarch"), compute("screen/ambient.hlsl", "CSAmbientUpsample")});
    s_global_cache.set_denoise_pipelines(
        {compute("screen/denoise.hlsl", "CSDenoiseTemporal"), compute("screen/denoise.hlsl", "CSDenoiseSpatial")});
    s_global_cache.set_reflection_pipelines({compute("screen/reflect.hlsl", "CSReflectTrace"),
                                             compute("screen/reflect.hlsl", "CSReflectResolve"),
                                             compute("screen/reflect.hlsl", "CSReflectUpsample")});
    s_global_cache.set_screen_debug_pipeline(compute("screen/debug.hlsl", "CSScreenDebug"));

    ShaderCompilerOptions cull_opts;
    cull_opts.stages[0] = {GRIShaderStage::Compute};
    cull_opts.count     = 1;

    SharedPtr<RenderShader> cs = ShaderCache::get().get_or_compile(engine_shaders_root / "compute" / "cull.hlsl",
                                                                   GRIShaderStage::Compute, cull_opts);
    if (cs)
    {
        SharedPtr<ComputePipelineEntry> cull = s_material_factory.get_or_create_compute(cs);
        IG_CORE_ASSERT(cull->pso, "Renderer: failed to create GPU cull PSO");
        s_global_cache.set_cull_pipeline(std::move(cull));
    }

    SharedPtr<RenderShader> cluster_cs = ShaderCache::get().get_or_compile(
        engine_shaders_root / "compute" / "light_clusters.hlsl", GRIShaderStage::Compute, cull_opts);
    if (cluster_cs)
    {
        SharedPtr<ComputePipelineEntry> clusters = s_material_factory.get_or_create_compute(cluster_cs);
        IG_CORE_ASSERT(clusters->pso, "Renderer: failed to create light cluster PSO");
        s_global_cache.set_light_cluster_pipeline(std::move(clusters));
    }

    const auto engine_compute = [&](const char* file) -> SharedPtr<ComputePipelineEntry>
    {
        SharedPtr<RenderShader> shader = ShaderCache::get().get_or_compile(engine_shaders_root / "compute" / file,
                                                                           GRIShaderStage::Compute, cull_opts);
        return shader ? s_material_factory.get_or_create_compute(shader) : nullptr;
    };
    s_global_cache.set_exposure_pipelines(engine_compute("histogram.hlsl"), engine_compute("adapt_exposure.hlsl"));

    PipelineContext context{engine_shaders_root};
    for (const RenderModuleId id : s_modules.order())
    {
        if (s_modules.is_enabled(id))
        {
            s_modules.get(id).create_pipelines(context);
        }
    }
}

void Renderer::shutdown()
{
    s_retired.clear();
    s_frame_alloc.shutdown();
    s_material_factory.clear();
    s_resource_cache.clear();
    s_black_cube.reset();
    s_black_texture.reset();
    s_no_shadow.reset();
    s_black_volume.reset();
    s_ltc_matrix.reset();
    s_ltc_amplitude.reset();
    s_default_material_params.reset();
    s_modules = {};
    ShaderCache::get().set_composition({});
}

void Renderer::begin_frame(GRIViewport* viewport)
{
    s_frame_alloc.begin_frame();
    get_global_cache().environments().advance_frame();
    s_retired.clear();

    GRICommandList& cmd = RenderSystem::get_command_list();
    cmd.begin_frame();
    // cmd.begin_drawing_viewport(viewport, nullptr);
}

void Renderer::end_frame()
{
    GRICommandList& cmd = RenderSystem::get_command_list();
    cmd.end_frame();
    RenderSystem::submit();

    s_frame_alloc.end_frame();
}

void Renderer::bind_no_screen_lighting(ShaderBinder& binder)
{
    // No screen space data: black's zero alpha says so.
    binder.texture("g_screen_indirect", s_black_texture.get());
    binder.texture("g_screen_bent", s_black_texture.get());
    binder.texture("g_screen_specular", s_black_texture.get());
    binder.texture("g_screen_depth", s_black_texture.get());
    binder.texture("g_contact", s_black_texture.get());
}

void Renderer::bind_ibl(ShaderBinder& binder, const EnvironmentMaps& environment)
{
    const SharedPtr<RenderTexture2D> lut = s_global_cache.get_brdf_lut();

    binder.texture("g_irradiance_cube", environment ? environment.irradiance->get_texture() : s_black_cube.get());
    binder.texture("g_prefilter_cube", environment ? environment.prefilter->get_texture() : s_black_cube.get());
    binder.texture("g_brdf_lut", lut ? lut->get_texture() : s_black_texture.get());
    binder.texture("g_shadow_cascades", s_no_shadow.get());
    binder.texture("g_shadow_local", s_no_shadow.get());
    binder.texture("g_ltc_matrix", s_ltc_matrix.get());
    binder.texture("g_ltc_amplitude", s_ltc_amplitude.get());
    binder.texture("g_aerial_scattering", s_black_volume.get());
    binder.texture("g_aerial_transmittance", s_black_volume.get());
    binder.texture("g_fog_volume", s_black_volume.get());
    bind_no_screen_lighting(binder);
}

void Renderer::draw_sky(GRICommandListBase& cmd_list, FrameUniformAllocator& uniforms,
                        const EnvironmentMaps& environment, const SkyCamera& camera, bool encoded, const GPUFog& fog,
                        GRITexture2D* fog_volume)
{
    const SharedPtr<Material> material = s_global_cache.get_sky_material(encoded);
    if (!material || !environment)
    {
        return;
    }
    GRICommandList&                         cmd    = GRICommandList::get(cmd_list);
    const FrameUniformAllocator::Allocation params = uniforms.allocate(&camera, sizeof(camera));

    ShaderBinder binder(cmd, *material->get_pipeline_entry());
    binder.uniform_buffer("g_camera", params.buffer, params.offset);
    binder.texture("g_sky", environment.radiance->get_texture());
    const FrameUniformAllocator::Allocation haze = uniforms.allocate(&fog, sizeof(fog));
    binder.uniform_buffer("g_fog", haze.buffer, haze.offset);
    binder.texture("g_irradiance", environment.irradiance->get_texture());
    binder.texture("g_fog_volume", fog_volume ? fog_volume : s_black_volume.get());
    cmd.draw_primitives(3);
}

void Renderer::draw_environment_preview(GRICommandListBase& cmd_list, FrameUniformAllocator& uniforms,
                                        GRITexture2D* cube, float mip, float exposure)
{
    const SharedPtr<Material> material = s_global_cache.get_preview_material();
    if (!material || !cube)
    {
        return;
    }
    const float                             values[4] = {mip, exposure, 0.0f, 0.0f};
    const FrameUniformAllocator::Allocation params    = uniforms.allocate(values, sizeof(values));

    GRICommandList& cmd = GRICommandList::get(cmd_list);
    ShaderBinder    binder(cmd, *material->get_pipeline_entry());
    binder.uniform_buffer("g_params", params.buffer, params.offset);
    binder.texture("g_cube", cube);
    cmd.draw_primitives(3);
}

void Renderer::evict(uint64_t key)
{
    s_resource_cache.evict(key);
}

bool Renderer::recompile_shader(const Path& source_path)
{
    ShaderCache&                  cache   = ShaderCache::get();
    ShaderCache::PendingRecompile pending = cache.prepare_recompile(source_path);
    if (!pending.ok())
    {
        return false;
    }

    pending.exchange();
    if (!s_material_factory.rebuild(pending.shaders()))
    {
        pending.exchange();
        cache.reject(source_path, "pipeline creation failed, see the console");
        return false;
    }
    cache.commit(pending);
    return true;
}

void Renderer::clear_pipeline_cache()
{
    s_material_factory.clear();
}
} // namespace Ignis
