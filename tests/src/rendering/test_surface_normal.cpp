#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Materials/MaterialFactory.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

using namespace Ignis;

namespace
{

// A quad in the XY plane filling the target, with top-left UV origin like every loaded texture.
constexpr const char* k_hlsl = R"(
#include "SurfaceNormal.hlsl"

struct VSOut
{
    float4 position : SV_POSITION;
    float3 world    : POSITION;
    float2 uv       : TEXCOORD;
};

VSOut VSMain(uint id : SV_VertexID)
{
    float2 p[3] = { float2(-1, -1), float2(3, -1), float2(-1, 3) };
    VSOut  o;
    o.position = float4(p[id], 0.5, 1.0);
    o.world    = float3(p[id].x * VIEW_X, p[id].y, 0.0);
    o.uv       = float2(0.5 + 0.5 * o.world.x * MIRROR_U, 0.5 - 0.5 * o.world.y);
    return o;
}

float4 PSMain(VSOut input) : SV_TARGET
{
#if USE_SCALE
    float3x3 world = float3x3(SCALE_X, 0, 0, 0, 1, 0, 0, 0, 1);
    float3   n     = transform_normal(world, normalize(float3(1, 1, 0)));
#else
    float3 n = surface_normal(input.world, float3(0, 0, 1), input.uv, float3(TS_X, TS_Y, 0.8),
                              float3(0, 0, VIEW_X));
#endif
    return float4(n * 0.5 + 0.5, 1.0);
}
)";

struct Probe
{
    float view_x   = 1.0f; // -1 looks at the quad from behind
    float mirror_u = 1.0f;
    float ts_x     = 0.0f;
    float ts_y     = 0.0f;
    bool  scale    = false;
    float scale_x  = 1.0f;
};

Math::Vec3f shade(const Probe& probe)
{
    const auto number = [](float value) { return "(" + std::to_string(value) + ")"; };

    ShaderCompilerOptions opts;
    opts.stages[0] = {GRIShaderStage::Vertex};
    opts.stages[1] = {GRIShaderStage::Pixel};
    opts.count     = 2;
    opts.defines   = {{"VIEW_X", number(probe.view_x)},       {"MIRROR_U", number(probe.mirror_u)},
                      {"TS_X", number(probe.ts_x)},           {"TS_Y", number(probe.ts_y)},
                      {"USE_SCALE", probe.scale ? "1" : "0"}, {"SCALE_X", number(probe.scale_x)}};
    const SharedPtr<RenderShader> vs =
        ShaderCache::get().get_or_compile(String(k_hlsl), "_surface_normal", GRIShaderStage::Vertex, opts);
    const SharedPtr<RenderShader> ps =
        ShaderCache::get().get_or_compile(String(k_hlsl), "_surface_normal", GRIShaderStage::Pixel, opts);
    REQUIRE(vs);
    REQUIRE(ps);

    GRIDepthStencilDesc ds;
    ds.depth_test  = false;
    ds.depth_write = false;
    GRIRasterDesc raster;
    raster.cull_mode                   = GRICullMode::None;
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
    const size_t centre = (2 * 4 + 2) * 4;
    const auto   decode = [&](size_t channel) { return pixels[centre + channel] / 255.0f * 2.0f - 1.0f; };
    return {decode(0), decode(1), decode(2)};
}

void check_normal(const Math::Vec3f& actual, const Math::Vec3f& expected)
{
    CHECK(actual.x == doctest::Approx(expected.x).epsilon(0.02));
    CHECK(actual.y == doctest::Approx(expected.y).epsilon(0.02));
    CHECK(actual.z == doctest::Approx(expected.z).epsilon(0.02));
}

} // namespace

TEST_SUITE("SurfaceNormal")
{
    TEST_CASE("normal_map_axes_follow_u_and_up")
    {
        IgnisTests::init_renderer();
        check_normal(shade({.ts_x = 0.6f}), {0.6f, 0.0f, 0.8f});
        check_normal(shade({.ts_y = 0.6f}), {0.0f, 0.6f, 0.8f});
        check_normal(shade({.mirror_u = -1.0f, .ts_x = 0.6f}), {-0.6f, 0.0f, 0.8f});
    }

    TEST_CASE("a_back_face_is_lit_with_the_flipped_normal")
    {
        IgnisTests::init_renderer();
        check_normal(shade({.view_x = -1.0f, .ts_x = 0.6f}), {0.6f, 0.0f, -0.8f});
    }

    TEST_CASE("normals_stay_perpendicular_under_non_uniform_and_mirrored_scale")
    {
        IgnisTests::init_renderer();
        check_normal(shade({.scale = true, .scale_x = 2.0f}), {0.4472f, 0.8944f, 0.0f});
        check_normal(shade({.scale = true, .scale_x = -1.0f}), {-0.7071f, 0.7071f, 0.0f});
    }
}
