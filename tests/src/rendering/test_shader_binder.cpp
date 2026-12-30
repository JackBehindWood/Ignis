#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

using namespace Ignis;

namespace
{

// Registers no C++ constant knows about.
constexpr const char* k_by_name_hlsl = R"(
struct Tint
{
    float4 value;
};
ConstantBuffer<Tint> g_tint   : register(b0, space7);
Texture2D<float4>    g_colour : register(t3, space5);
float4 VSMain(uint id : SV_VertexID) : SV_POSITION
{
    return float4(float2((id << 1) & 2, id & 2) * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.5, 1.0);
}
float4 PSMain() : SV_TARGET { return g_colour.Load(int3(0, 0, 0)) * g_tint.value; }
)";

struct Program
{
    const char*    file;
    GRIShaderStage first;
    const char*    entry;
};

// Every define set the engine or editor compiles a shader with.
const Vector<Vector<Pair<String, String>>> k_variants = {
    {},
    {{"IG_MASKED", "1"}},
    {{"IG_MASKED", "1"}, {"IG_DEPTH_ONLY", "1"}},
    {{"IG_ENCODE", "1"}},
    {{"IG_SAMPLES", "4"}},
    {{"IG_PASSTHROUGH", "1"}},
    {{"IG_PASSTHROUGH", "1"}, {"IG_SAMPLES", "4"}},
    {{"IG_LINEAR_OUT", "1"}},
};

const Program k_compute[] = {
    {"compute/cull.hlsl", GRIShaderStage::Compute, "CSMain"},
    {"ibl/equirect_to_cube.hlsl", GRIShaderStage::Compute, "CSMain"},
    {"ibl/irradiance.hlsl", GRIShaderStage::Compute, "CSMain"},
    {"ibl/prefilter.hlsl", GRIShaderStage::Compute, "CSPrefilter"},
    {"ibl/brdf_lut.hlsl", GRIShaderStage::Compute, "CSMain"},
    {"compute/histogram.hlsl", GRIShaderStage::Compute, "CSMain"},
    {"compute/adapt_exposure.hlsl", GRIShaderStage::Compute, "CSMain"},
};

Vector<MergedPipelineReflection> all_layouts()
{
    const Path engine(IG_ENGINE_SHADERS_DIR);
    const Path editor = engine / ".." / ".." / "editor" / "resources" / "shaders";

    Vector<Path> graphics;
    for (const char* file : {"geometry/pbr.hlsl", "geometry/error.hlsl", "geometry/selection_mask.hlsl", "sky/sky.hlsl",
                             "post/develop.hlsl", "post/output.hlsl", "modules/post/bloom.hlsl",
                             "post/depth_resolve.hlsl", "ibl/preview.hlsl"})
    {
        graphics.push_back(engine / file);
    }
    for (const auto& file : Filesystem::directory_iterator(editor))
    {
        if (file.path().extension() == ".hlsl")
        {
            graphics.push_back(file.path());
        }
    }

    Vector<MergedPipelineReflection> layouts;
    for (const Path& path : graphics)
    {
        for (const auto& defines : k_variants)
        {
            ShaderCompilerOptions opts;
            opts.defines  = defines;
            const auto vs = ShaderCache::get().get_or_compile(path, GRIShaderStage::Vertex, opts);
            const auto ps = ShaderCache::get().get_or_compile(path, GRIShaderStage::Pixel, opts);
            REQUIRE(vs);
            REQUIRE(ps);
            layouts.push_back(MergedPipelineReflection::merge(&vs->get_reflection(), &ps->get_reflection()));
        }
    }
    for (const Program& program : k_compute)
    {
        ShaderCompilerOptions opts;
        opts.stages[0] = {GRIShaderStage::Compute, program.entry};
        opts.count     = 1;
        const auto cs  = ShaderCache::get().get_or_compile(engine / program.file, GRIShaderStage::Compute, opts);
        REQUIRE(cs);
        layouts.push_back(MergedPipelineReflection::merge_compute(cs->get_reflection()));
    }
    return layouts;
}

} // namespace

TEST_SUITE("ShaderBinder")
{
    TEST_CASE("resources_bind_by_name_wherever_the_shader_put_them")
    {
        IgnisTests::init_renderer();
        ShaderCompilerOptions opts;
        opts.stages[0] = {GRIShaderStage::Vertex};
        opts.stages[1] = {GRIShaderStage::Pixel};
        opts.count     = 2;
        const auto vs  = ShaderCache::get().get_or_compile(k_by_name_hlsl, "_by_name", GRIShaderStage::Vertex, opts);
        const auto ps  = ShaderCache::get().get_or_compile(k_by_name_hlsl, "_by_name", GRIShaderStage::Pixel, opts);
        REQUIRE(vs);
        REQUIRE(ps);

        GRIDepthStencilDesc ds;
        ds.depth_test  = false;
        ds.depth_write = false;
        GRIRasterDesc raster;
        raster.cull_mode    = GRICullMode::None;
        const auto material = Renderer::get_material_factory().get_or_create(
            vs, ps, "", RenderTargetLayout::single(GRIPixelFormat::RGBA8Unorm, GRIPixelFormat::Unknown), ds, raster);

        const uint8_t    texel[4] = {255, 255, 255, 255};
        GRITexture2DDesc desc;
        desc.width = desc.height     = 1;
        desc.format                  = GRIPixelFormat::RGBA8Unorm;
        desc.initial_data            = texel;
        desc.initial_data_size       = sizeof(texel);
        const GRITexture2DPtr colour = RenderSystem::get_gri()->create_texture2d(desc);
        desc.width = desc.height     = 4;
        desc.initial_data            = nullptr;
        desc.initial_data_size       = 0;
        const GRITexture2DPtr target = RenderSystem::get_gri()->create_texture2d(desc);

        const float   tint[4] = {0.0f, 1.0f, 0.0f, 1.0f};
        GRIBufferDesc buffer_desc;
        buffer_desc.size          = sizeof(tint);
        buffer_desc.usage         = GRIBufferUsage::UniformBuffer;
        const GRIBufferPtr buffer = RenderSystem::get_gri()->create_buffer(buffer_desc, tint);

        GRICommandList& cmd = RenderSystem::get_command_list();
        cmd.begin_frame();
        GRIRenderPassInfo pass;
        pass.colour_targets[0].render_target = target.get();
        pass.colour_targets[0].load_action   = GRILoadAction::Clear;
        pass.colour_targets[0].store_action  = GRIStoreAction::Store;
        pass.num_explicit_colour_targets     = 1;
        cmd.begin_render_pass(pass);
        ShaderBinder binder(cmd, *material->get_pipeline_entry());
        CHECK(binder.texture("g_colour", colour.get()));
        CHECK(binder.uniform_buffer("g_tint", buffer.get()));
        CHECK_FALSE(binder.texture("g_absent", colour.get()));
        CHECK_FALSE(binder.uniform_buffer("g_colour", buffer.get()));
        cmd.draw_primitives(3);
        cmd.end_render_pass();
        cmd.end_frame();
        RenderSystem::submit();

        Vector<uint8_t> pixels;
        RenderSystem::get_gri()->read_texture_sync(target.get(), 0, 0, pixels);
        CHECK(int(pixels[0]) == 0);
        CHECK(int(pixels[1]) == 255);
    }

    TEST_CASE("every_name_the_cpu_binds_is_declared_by_some_shader")
    {
        IgnisTests::init_renderer();
        const Vector<MergedPipelineReflection> layouts = all_layouts();
        for (const char* name : {"g_frame",
                                 "g_material",
                                 "g_instances",
                                 "g_visible_indices",
                                 "g_lights",
                                 "g_irradiance_cube",
                                 "g_prefilter_cube",
                                 "g_brdf_lut",
                                 "g_ltc_matrix",
                                 "g_ltc_amplitude",
                                 "g_shadow_cascades",
                                 "g_shadow_local",
                                 "g_camera",
                                 "g_sky",
                                 "g_params",
                                 "g_cube",
                                 "g_hdr",
                                 "g_meter",
                                 "g_adapt",
                                 "g_histogram",
                                 "g_exposure",
                                 "g_readback",
                                 "g_depth",
                                 "g_mask",
                                 "g_cull",
                                 "g_input",
                                 "g_visible",
                                 "g_counter",
                                 "g_equirect",
                                 "g_env_cube",
                                 "g_output",
                                 "g_ibl_sampler"})
        {
            INFO(std::string(name));
            CHECK(std::any_of(layouts.begin(), layouts.end(),
                              [&](const MergedPipelineReflection& layout) { return layout.find(name) != nullptr; }));
        }
    }

    // The backend indexes textures by binding and buffers by set, so two names must not share one.
    TEST_CASE("no_two_resources_of_a_pipeline_share_a_slot")
    {
        IgnisTests::init_renderer();
        for (const MergedPipelineReflection& layout : all_layouts())
        {
            UnorderedMap<uint64_t, String> slots;
            for (const MergedResourceBinding& resource : layout.bindings)
            {
                if (resource.is_unbounded || resource.type == MergedResourceType::SeparateSampler)
                {
                    continue;
                }
                const bool     buffer = resource.type == MergedResourceType::UniformBuffer ||
                                        resource.type == MergedResourceType::StorageBuffer;
                const uint64_t slot   = buffer ? (1ull << 32) | resource.set : resource.binding;
                INFO(resource.name);
                const auto [it, added] = slots.emplace(slot, resource.name);
                CHECK_MESSAGE(added, resource.name << " shares a slot with " << it->second);
            }
        }
    }
}
