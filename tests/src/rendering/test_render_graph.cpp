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

struct HistoryFrame
{
    bool            previous_valid = false;
    Vector<uint8_t> previous;
};

// Writes one colour into the history and copies out what the frame before it left there.
HistoryFrame run_history_frame(RGHistoryTexture& history, const Material& copy, uint32_t size, GRIClearValue colour)
{
    const GRITexture2DPtr output = make_output();
    GRICommandList&       cmd    = RenderSystem::get_command_list();
    cmd.begin_frame();
    RGBuilder     builder;
    RGTextureDesc desc;
    desc.width = desc.height              = size;
    const RGHistoryTextureHandles handles = builder.import_history("history", history, desc);

    builder.write_render_target(0, handles.current, RGColorAttachmentDesc::clear(colour));
    builder.add_graphics_pass("Write", [](const RGResources&, GRICommandList&) {});

    const RGTextureHandle target = builder.import_texture("output", output.get());
    builder.read_texture(handles.previous);
    builder.write_render_target(0, target, RGColorAttachmentDesc::clear());
    builder.add_graphics_pass("Copy",
                              [&copy, handles](const RGResources& resources, GRICommandList& cmd)
                              {
                                  ShaderBinder binder(cmd, *copy.get_pipeline_entry());
                                  binder.texture("g_source", resources.get(handles.previous));
                                  cmd.draw_primitives(3);
                              });
    builder.execute(cmd);
    cmd.end_frame();
    RenderSystem::submit();

    HistoryFrame frame{handles.previous_valid, {}};
    RenderSystem::get_gri()->read_texture_sync(output.get(), 0, 0, frame.previous);
    return frame;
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
    TEST_CASE("a_history_holds_what_the_last_frame_wrote")
    {
        IgnisTests::init_renderer();
        const SharedPtr<Material> copy  = copy_material();
        const GRIClearValue       red   = {1.0f, 0.0f, 0.0f, 1.0f};
        const GRIClearValue       green = {0.0f, 1.0f, 0.0f, 1.0f};
        RGHistoryTexture          history;

        CHECK_FALSE(run_history_frame(history, *copy, 4, red).previous_valid);

        const HistoryFrame second = run_history_frame(history, *copy, 4, green);
        CHECK(second.previous_valid);
        CHECK(int(second.previous[0]) == 255);
        CHECK(int(second.previous[1]) == 0);

        CHECK(int(run_history_frame(history, *copy, 4, red).previous[1]) == 255);

        history.invalidate();
        CHECK_FALSE(run_history_frame(history, *copy, 4, red).previous_valid);
        CHECK_FALSE(run_history_frame(history, *copy, 8, red).previous_valid);
        CHECK(run_history_frame(history, *copy, 8, red).previous_valid);
    }

    TEST_CASE("a_history_nothing_writes_does_not_advance")
    {
        IgnisTests::init_renderer();
        RGHistoryBuffer    history;
        const RGBufferDesc desc{16, GRIBufferUsage::StorageBuffer};
        GRICommandList&    cmd = RenderSystem::get_command_list();

        const auto run = [&](bool write)
        {
            cmd.begin_frame();
            RGBuilder                    builder;
            const RGHistoryBufferHandles handles = builder.import_history("history", history, desc);
            GRIBuffer*                   current = nullptr;
            if (write)
            {
                builder.write_storage_buffer(handles.current);
                builder.add_compute_pass("Write", [&current, handles](const RGResources& resources, GRICommandList&)
                                         { current = resources.get(handles.current); });
            }
            builder.execute(cmd);
            cmd.end_frame();
            RenderSystem::submit();
            return Pair<bool, GRIBuffer*>{handles.previous_valid, current};
        };

        const auto first = run(true);
        CHECK(run(false).first);
        const auto third = run(true);
        CHECK(third.first == true);
        CHECK(third.second != first.second);
    }
}
