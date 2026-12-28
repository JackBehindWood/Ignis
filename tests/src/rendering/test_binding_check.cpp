#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/GRI/GRIBindingTracker.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

using namespace Ignis;

namespace
{

const Vector<GRIRequiredBinding> k_required = {
    {{1, 0}, GRIBindingKind::Buffer, GRIShaderStage::Pixel, "g_buffer"},
    {{2, 3}, GRIBindingKind::Texture, GRIShaderStage::Pixel, "g_texture"},
};

} // namespace

TEST_SUITE("BindingCheck")
{
    TEST_CASE("the_first_unbound_resource_is_reported")
    {
        GRIBindingTracker tracker;
        tracker.reset(&k_required);
        REQUIRE(tracker.missing());
        CHECK(tracker.missing()->name == "g_buffer");

        tracker.bind({1, 0}, GRIBindingKind::Buffer, GRIShaderStage::Vertex);
        CHECK(tracker.missing()->name == "g_buffer");
        tracker.bind({1, 0}, GRIBindingKind::Buffer, GRIShaderStage::Pixel);
        CHECK(tracker.missing()->name == "g_texture");
        tracker.bind({2, 3}, GRIBindingKind::Texture, GRIShaderStage::Pixel);
        CHECK(tracker.missing() == nullptr);

        // What an earlier pipeline bound at the same slot does not count.
        tracker.reset(&k_required);
        REQUIRE(tracker.missing());
        CHECK(tracker.missing()->name == "g_buffer");
    }

    TEST_CASE("pipelines_require_their_buffers_and_textures_only")
    {
        IgnisTests::init_renderer();
        constexpr const char* source = R"(
Texture2D<float4> g_colour   : register(t0, space2);
Texture2D<float4> g_bindless[] : register(t0, space0);
SamplerState      g_sampler  : register(s0, space2);
float4 VSMain(uint id : SV_VertexID) : SV_POSITION { return float4(id, 0.0, 0.0, 1.0); }
float4 PSMain() : SV_TARGET
{
    return g_colour.Sample(g_sampler, 0.0) + g_bindless[1].Sample(g_sampler, 0.0);
}
)";
        ShaderCompilerOptions opts;
        opts.stages[0] = {GRIShaderStage::Vertex};
        opts.stages[1] = {GRIShaderStage::Pixel};
        opts.count     = 2;
        const auto vs  = ShaderCache::get().get_or_compile(source, "_required", GRIShaderStage::Vertex, opts);
        const auto ps  = ShaderCache::get().get_or_compile(source, "_required", GRIShaderStage::Pixel, opts);
        REQUIRE(vs);
        REQUIRE(ps);
        const auto material = Renderer::get_material_factory().get_or_create(
            vs, ps, "", RenderTargetLayout::single(GRIPixelFormat::RGBA8Unorm, GRIPixelFormat::Unknown));

        const Vector<GRIRequiredBinding>& required = material->get_pipeline_state()->required_bindings;
        REQUIRE(required.size() == 1);
        CHECK(required[0].name == "g_colour");
    }
}
