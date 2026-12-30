#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBarrier.h"
#include "Ignis/Rendering/RenderGraph/RGBindingSet.h"
#include "Ignis/Rendering/RenderGraph/RGBlackboard.h"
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
    TEST_CASE("a_hazard_is_found_however_far_back_the_last_access_was")
    {
        IgnisTests::init_renderer();
        const GRITexture2DPtr a = make_output();
        const GRITexture2DPtr b = make_output();
        RGHazardTracker       tracker;
        Vector<RGBarrier>     out;
        tracker.access(a.get(), GRIAccessFlags::ComputeWrite, 0, out);
        tracker.access(b.get(), GRIAccessFlags::ComputeWrite, 1, out);
        CHECK(out.empty());

        tracker.access(a.get(), GRIAccessFlags::ComputeRead, 2, out);
        REQUIRE(out.size() == 1);
        CHECK(out[0].producer == 0);
        CHECK(out[0].consumer == 2);

        // Reading again waits for the write again; reading never waits for reading.
        tracker.access(a.get(), GRIAccessFlags::GraphicsShaderRead, 3, out);
        REQUIRE(out.size() == 2);
        CHECK(out[1].producer == 0);

        // A write waits for the last read, and the next one for that write.
        tracker.access(a.get(), GRIAccessFlags::ComputeWrite, 4, out);
        REQUIRE(out.size() == 3);
        CHECK(out[2].producer == 3);
        tracker.access(a.get(), GRIAccessFlags::ComputeWrite, 5, out);
        REQUIRE(out.size() == 4);
        CHECK(out[3].producer == 4);

        tracker.reset();
        tracker.access(a.get(), GRIAccessFlags::ComputeRead, 0, out);
        CHECK(out.size() == 4);
    }

    TEST_CASE("a_blackboard_hands_back_what_was_put_on_it_until_cleared")
    {
        struct Entry
        {
            int value = 0;
        };
        RGBlackboard board;
        CHECK(board.find<Entry>() == nullptr);
        board.add<Entry>().value = 3;
        REQUIRE(board.find<Entry>());
        CHECK(board.add<Entry>().value == 3);
        board.clear();
        CHECK(board.find<Entry>() == nullptr);
        CHECK(board.add<Entry>().value == 0);
    }

    TEST_CASE("a_binding_set_leaves_out_what_was_never_made")
    {
        RGBindingSet set;
        set.add("g_missing", RGTextureHandle{});
        set.add("g_present", RGTextureHandle{3});
        REQUIRE(set.size() == 1);
        CHECK(String(set.begin()->name) == "g_present");
    }

    TEST_CASE("a_pass_is_timed_under_the_scopes_it_was_added_in")
    {
        IgnisTests::init_renderer();
        const SharedPtr<Material> copy   = copy_material();
        const GRITexture2DPtr     output = make_output();

        GRICommandList& cmd = RenderSystem::get_command_list();
        cmd.begin_frame();
        RGBuilder builder;
        {
            IG_RG_EVENT_SCOPE(builder, "Outer");
            IG_RG_EVENT_SCOPE(builder, "Inner");
            add_chain(builder, *copy, {1.0f, 0.0f, 0.0f, 1.0f}, output.get());
        }
        builder.execute(cmd);
        cmd.end_frame();
        RenderSystem::submit();
        RenderSystem::get_gri()->wait_for_frames(0);

        const Vector<GRIPassTiming>& timings = RenderSystem::get_gri()->get_pass_timings();
        REQUIRE_FALSE(timings.empty());
        for (const GRIPassTiming& timing : timings)
        {
            CHECK(timing.event == "Outer/Inner");
        }
    }

    TEST_CASE("passes_on_the_same_targets_share_an_encoder")
    {
        IgnisTests::init_renderer();
        const GRITexture2DPtr shared = make_output();
        const GRITexture2DPtr other  = make_output();

        const auto run = [&](const RGColorAttachmentDesc& second)
        {
            GRICommandList& cmd = RenderSystem::get_command_list();
            cmd.begin_frame();
            RGBuilder             builder;
            const RGTextureHandle target = builder.import_texture("shared", shared.get());
            const RGTextureHandle apart  = builder.import_texture("other", other.get());
            builder.write_render_target(0, target, RGColorAttachmentDesc::clear({0.0f, 0.0f, 1.0f, 1.0f}));
            builder.add_graphics_pass("First", [](const RGResources&, GRICommandList&) {});
            builder.write_render_target(0, apart, RGColorAttachmentDesc::clear());
            builder.add_graphics_pass("Apart", [](const RGResources&, GRICommandList&) {});
            builder.write_render_target(0, target, second);
            builder.add_graphics_pass("Second", [](const RGResources&, GRICommandList&) {});
            builder.execute(cmd);
            cmd.end_frame();
            RenderSystem::submit();
            RenderSystem::get_gri()->wait_for_frames(0);

            Vector<String> names;
            for (const GRIPassTiming& timing : RenderSystem::get_gri()->get_pass_timings())
            {
                names.push_back(timing.name);
            }
            return names;
        };

        Vector<uint8_t> pixels;
        CHECK(run(RGColorAttachmentDesc::load()) == Vector<String>{"First + Second", "Apart"});
        RenderSystem::get_gri()->read_texture_sync(shared.get(), 0, 0, pixels);
        CHECK(pixels[0] == 0);
        CHECK(pixels[2] == 255);

        CHECK(run(RGColorAttachmentDesc::clear({0.0f, 1.0f, 0.0f, 1.0f})) ==
              Vector<String>{"First", "Apart", "Second"});
        RenderSystem::get_gri()->read_texture_sync(shared.get(), 0, 0, pixels);
        CHECK(pixels[1] == 255);
    }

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
    TEST_CASE("a_read_between_two_writes_sees_the_first")
    {
        IgnisTests::init_renderer();
        const SharedPtr<Material> copy   = copy_material();
        const GRITexture2DPtr     shared = make_output();
        const GRITexture2DPtr     first  = make_output();
        const GRITexture2DPtr     second = make_output();

        GRICommandList& cmd = RenderSystem::get_command_list();
        cmd.begin_frame();
        RGBuilder             builder;
        const RGTextureHandle source = builder.import_texture("shared", shared.get());

        const auto fill = [&](GRIClearValue colour)
        {
            builder.write_render_target(0, source, RGColorAttachmentDesc::clear(colour));
            builder.add_graphics_pass("Fill", [](const RGResources&, GRICommandList&) {});
        };
        const auto copy_to = [&](const char* name, GRITexture2D* output)
        {
            const RGTextureHandle target = builder.import_texture(name, output);
            builder.read_texture(source);
            builder.write_render_target(0, target, RGColorAttachmentDesc::clear());
            builder.add_graphics_pass("Copy",
                                      [&copy, source](const RGResources& resources, GRICommandList& list)
                                      {
                                          ShaderBinder binder(list, *copy->get_pipeline_entry());
                                          binder.texture("g_source", resources.get(source));
                                          list.draw_primitives(3);
                                      });
        };
        fill({1.0f, 0.0f, 0.0f, 1.0f});
        copy_to("first", first.get());
        fill({0.0f, 1.0f, 0.0f, 1.0f});
        copy_to("second", second.get());
        builder.execute(cmd);
        cmd.end_frame();
        RenderSystem::submit();

        Vector<uint8_t> before;
        Vector<uint8_t> after;
        RenderSystem::get_gri()->read_texture_sync(first.get(), 0, 0, before);
        RenderSystem::get_gri()->read_texture_sync(second.get(), 0, 0, after);
        CHECK(int(before[0]) == 255);
        CHECK(int(before[1]) == 0);
        CHECK(int(after[1]) == 255);
    }

    // What the deferred path records: depth is read, then written again by a pass that also shares the reader's target.
    TEST_CASE("a_later_writer_of_what_a_pass_read_does_not_make_a_cycle")
    {
        IgnisTests::init_renderer();
        const SharedPtr<Material> copy   = copy_material();
        const GRITexture2DPtr     output = make_output();

        GRICommandList& cmd = RenderSystem::get_command_list();
        cmd.begin_frame();
        RGBuilder     builder;
        RGTextureDesc desc;
        desc.width = desc.height     = 4;
        const RGTextureHandle source = builder.create_texture("source", desc);
        const RGTextureHandle target = builder.import_texture("output", output.get());

        builder.write_render_target(0, source, RGColorAttachmentDesc::clear({1.0f, 0.0f, 0.0f, 1.0f}));
        builder.add_graphics_pass("Fill", [](const RGResources&, GRICommandList&) {});

        builder.read_texture(source);
        builder.write_render_target(0, target, RGColorAttachmentDesc::clear());
        builder.add_graphics_pass("Copy",
                                  [&copy, source](const RGResources& resources, GRICommandList& list)
                                  {
                                      ShaderBinder binder(list, *copy->get_pipeline_entry());
                                      binder.texture("g_source", resources.get(source));
                                      list.draw_primitives(3);
                                  });

        builder.write_render_target(0, source);
        builder.write_render_target(1, target, {GRILoadAction::Load, GRIStoreAction::Store, {}});
        builder.add_graphics_pass("Overwrite", [](const RGResources&, GRICommandList&) {});
        builder.execute(cmd);
        cmd.end_frame();
        RenderSystem::submit();

        Vector<uint8_t> pixels;
        RenderSystem::get_gri()->read_texture_sync(output.get(), 0, 0, pixels);
        CHECK(int(pixels[0]) == 255);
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
