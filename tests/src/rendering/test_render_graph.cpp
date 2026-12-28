#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

using namespace Ignis;

namespace
{

constexpr const char* k_copy_hlsl = R"(
Texture2D<float4> g_source : register(t0);
float4 VSMain(uint id : SV_VertexID) : SV_POSITION
{
    return float4(float2((id << 1) & 2, id & 2) * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.5, 1.0);
}
float4 PSMain() : SV_TARGET { return g_source.Load(int3(0, 0, 0)); }
)";

SharedPtr<Material> copy_material()
{
    ShaderCompilerOptions opts;
    opts.stages[0] = {GRIShaderStage::Vertex};
    opts.stages[1] = {GRIShaderStage::Pixel};
    opts.count     = 2;
    const auto vs  = ShaderCache::get().get_or_compile(k_copy_hlsl, "_copy", GRIShaderStage::Vertex, opts);
    const auto ps  = ShaderCache::get().get_or_compile(k_copy_hlsl, "_copy", GRIShaderStage::Pixel, opts);
    REQUIRE(vs);
    REQUIRE(ps);
    GRIDepthStencilDesc ds;
    ds.depth_test  = false;
    ds.depth_write = false;
    GRIRasterDesc raster;
    raster.cull_mode = GRICullMode::None;
    return Renderer::get_material_factory().get_or_create(
        vs, ps, "", RenderTargetLayout::single(GRIPixelFormat::RGBA8Unorm, GRIPixelFormat::Unknown), ds, raster);
}

GRITexture2DPtr make_output()
{
    GRITexture2DDesc desc;
    desc.width = desc.height = 4;
    desc.format              = GRIPixelFormat::RGBA8Unorm;
    return RenderSystem::get_gri()->create_texture2d(desc);
}

// Clears a transient to one colour, then copies it out: two passes that depend only on each other.
void add_chain(RGBuilder& builder, const Material& copy, GRIClearValue colour, GRITexture2D* output)
{
    RGTextureDesc desc;
    desc.width = desc.height         = 4;
    const RGTextureHandle transient  = builder.create_texture("transient", desc);
    const RGTextureHandle undeclared = builder.create_texture("undeclared", desc);
    builder.write_render_target(0, transient, RGColorAttachmentDesc::clear(colour));
    builder.add_graphics_pass("Fill", [](const RGResources&, GRICommandList&) {});

    const RGTextureHandle target = builder.import_texture("output", output);
    builder.read_texture(transient);
    builder.write_render_target(0, target, RGColorAttachmentDesc::clear());
    builder.add_graphics_pass("Copy",
                              [&copy, transient, undeclared](const RGResources& resources, GRICommandList& cmd)
                              {
                                  CHECK(resources.try_get(undeclared) == nullptr);
                                  ShaderBinder binder(cmd, *copy.get_pipeline_entry());
                                  binder.texture("g_source", resources.get(transient));
                                  cmd.draw_primitives(3);
                              });
}

} // namespace

TEST_SUITE("RenderGraph")
{
    TEST_CASE("interleaved_chains_do_not_share_a_live_transient")
    {
        IgnisTests::init_renderer();
        const SharedPtr<Material> copy   = copy_material();
        const GRITexture2DPtr     first  = make_output();
        const GRITexture2DPtr     second = make_output();

        GRICommandList& cmd = RenderSystem::get_command_list();
        cmd.begin_frame();
        RGBuilder builder;
        add_chain(builder, *copy, {1.0f, 0.0f, 0.0f, 1.0f}, first.get());
        add_chain(builder, *copy, {0.0f, 1.0f, 0.0f, 1.0f}, second.get());
        builder.execute(cmd);
        cmd.end_frame();
        RenderSystem::submit();

        Vector<uint8_t> red;
        Vector<uint8_t> green;
        RenderSystem::get_gri()->read_texture_sync(first.get(), 0, 0, red);
        RenderSystem::get_gri()->read_texture_sync(second.get(), 0, 0, green);
        CHECK(int(red[0]) == 255);
        CHECK(int(red[1]) == 0);
        CHECK(int(green[1]) == 255);
    }
}
