#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

using namespace Ignis;

namespace
{

constexpr const char* k_two_targets_hlsl = R"(
float4 VSMain(uint id : SV_VertexID) : SV_POSITION
{
    return float4(float2((id << 1) & 2, id & 2) * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.5, 1.0);
}
struct Targets
{
    float4 first  : SV_TARGET0;
    float4 second : SV_TARGET1;
};
Targets PSMain()
{
    Targets o;
    o.first  = float4(1.0, 0.0, 0.0, 1.0);
    o.second = float4(0.0, 1.0, 0.0, 1.0);
    return o;
}
)";

} // namespace

TEST_SUITE("ColorTargets")
{
    TEST_CASE("one_pipeline_writes_two_targets_of_different_formats")
    {
        IgnisTests::init_renderer();
        ShaderCompilerOptions opts;
        opts.stages[0] = {GRIShaderStage::Vertex};
        opts.stages[1] = {GRIShaderStage::Pixel};
        opts.count     = 2;
        const auto vs =
            ShaderCache::get().get_or_compile(k_two_targets_hlsl, "_two_targets", GRIShaderStage::Vertex, opts);
        const auto ps =
            ShaderCache::get().get_or_compile(k_two_targets_hlsl, "_two_targets", GRIShaderStage::Pixel, opts);
        REQUIRE(vs);
        REQUIRE(ps);

        RenderTargetLayout layout;
        layout.colors[0]  = GRIPixelFormat::RGBA8Unorm;
        layout.colors[1]  = GRIPixelFormat::BGRA8Unorm;
        layout.num_colors = 2;
        GRIDepthStencilDesc ds;
        ds.depth_test  = false;
        ds.depth_write = false;
        GRIRasterDesc raster;
        raster.cull_mode    = GRICullMode::None;
        const auto material = Renderer::get_material_factory().get_or_create(vs, ps, "", layout, ds, raster);

        GRITexture2DPtr   targets[2];
        GRIRenderPassInfo pass;
        for (uint32_t i = 0; i < 2; ++i)
        {
            GRITexture2DDesc desc;
            desc.width = desc.height             = 4;
            desc.format                          = layout.colors[i];
            targets[i]                           = RenderSystem::get_gri()->create_texture2d(desc);
            pass.colour_targets[i].render_target = targets[i].get();
            pass.colour_targets[i].load_action   = GRILoadAction::Clear;
            pass.colour_targets[i].store_action  = GRIStoreAction::Store;
        }
        pass.num_explicit_colour_targets = 2;

        GRICommandList& cmd = RenderSystem::get_command_list();
        cmd.begin_frame();
        cmd.begin_render_pass(pass);
        cmd.set_graphics_pipeline_state(material->get_pipeline_state());
        cmd.draw_primitives(3);
        cmd.end_render_pass();
        cmd.end_frame();
        RenderSystem::submit();

        Vector<uint8_t> first;
        Vector<uint8_t> second;
        RenderSystem::get_gri()->read_texture_sync(targets[0].get(), 0, 0, first);
        RenderSystem::get_gri()->read_texture_sync(targets[1].get(), 0, 0, second);
        CHECK(int(first[0]) == 255);
        CHECK(int(first[1]) == 0);
        CHECK(int(second[1]) == 255);
        CHECK(int(second[2]) == 0);
    }
}
