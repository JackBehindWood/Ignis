#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Materials/MaterialFactory.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

using namespace Ignis;

namespace
{

// A triangle that covers the whole target, listed counter-clockwise on screen.
constexpr const char* k_hlsl = R"(
float4 VSMain(uint id : SV_VertexID) : SV_POSITION
{
    float2 p[3] = { float2(-1, -1), float2(3, -1), float2(-1, 3) };
    return float4(p[id], 0.5, 1.0);
}
float4 PSMain() : SV_TARGET { return float4(1.0, 1.0, 1.0, 1.0); }
)";

bool draws_with(bool front_face_ccw)
{
    ShaderCompilerOptions opts;
    opts.stages[0] = {GRIShaderStage::Vertex};
    opts.stages[1] = {GRIShaderStage::Pixel};
    opts.count     = 2;
    const SharedPtr<RenderShader> vs =
        ShaderCache::get().get_or_compile(String(k_hlsl), "_winding", GRIShaderStage::Vertex, opts);
    const SharedPtr<RenderShader> ps =
        ShaderCache::get().get_or_compile(String(k_hlsl), "_winding", GRIShaderStage::Pixel, opts);
    REQUIRE(vs);
    REQUIRE(ps);

    GRIDepthStencilDesc ds;
    ds.depth_test  = false;
    ds.depth_write = false;
    GRIRasterDesc raster;
    raster.front_face_ccw              = front_face_ccw;
    const SharedPtr<Material> material = Renderer::get_material_factory().get_or_create(
        vs, ps, "", RenderTargetLayout::single(GRIPixelFormat::RGBA8Unorm, GRIPixelFormat::Unknown), ds, raster, {});

    GRITexture2DDesc target_desc;
    target_desc.width      = 4;
    target_desc.height     = 4;
    target_desc.format     = GRIPixelFormat::RGBA8Unorm;
    GRITexture2DPtr target = RenderSystem::get_gri()->create_texture2d(target_desc);

    GRICommandList& cmd = RenderSystem::get_command_list();
    cmd.begin_frame();
    GRIRenderPassInfo pass;
    pass.colour_targets[0].render_target = target.get();
    pass.colour_targets[0].load_action   = GRILoadAction::Clear;
    pass.colour_targets[0].store_action  = GRIStoreAction::Store;
    pass.num_explicit_colour_targets     = 1;
    cmd.begin_render_pass(pass);
    cmd.set_graphics_pipeline_state(material->get_pipeline_state());
    cmd.draw_primitives(3);
    cmd.end_render_pass();
    cmd.end_frame();
    RenderSystem::submit();

    Vector<uint8_t> pixels;
    RenderSystem::get_gri()->read_texture_sync(target.get(), 0, 0, pixels);
    return pixels[0] == 255;
}

} // namespace

TEST_SUITE("Winding")
{
    TEST_CASE("front_face_setting_reaches_the_rasteriser")
    {
        IgnisTests::init_renderer();
        CHECK(draws_with(true));
        CHECK_FALSE(draws_with(false));
    }

    TEST_CASE("an_outward_counter_clockwise_face_is_clockwise_on_screen")
    {
        // The +X face of a cube, wound as the primitives and OBJ meshes are, seen from outside.
        const Math::Vec3f corners[3] = {{0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
        const Math::Mat4f vp = Math::perspective(0.7854f, 1.0f, 0.1f, 10.0f) *
                               Math::look_at(Math::Vec3f{3.0f, 0.0f, 0.0f}, Math::Vec3f::zero(), {0.0f, 1.0f, 0.0f});
        Math::Vec2f       ndc[3];
        for (int i = 0; i < 3; ++i)
        {
            const Math::Vec4f clip = vp * Math::Vec4f(corners[i], 1.0f);
            ndc[i]                 = {clip.x / clip.w, clip.y / clip.w};
        }
        const float twice_area =
            (ndc[1].x - ndc[0].x) * (ndc[2].y - ndc[0].y) - (ndc[2].x - ndc[0].x) * (ndc[1].y - ndc[0].y);
        CHECK(twice_area < 0.0f);
    }
}
