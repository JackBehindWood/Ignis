#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"

#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/GRI/GRI.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Rendering/Materials/MaterialFactory.h"

using namespace Ignis;

namespace
{

constexpr uint32_t k_size = 4;

const char* k_volume_shader = R"(
RWTexture3D<float4> g_volume : register(u0, space9);
Texture3D<float4>   g_source : register(t1, space9);
RWTexture2D<float4> g_result : register(u2, space9);
SamplerState        g_ibl_sampler : register(s0);

[numthreads(4, 4, 4)]
void CSWrite(uint3 id : SV_DispatchThreadID)
{
    g_volume[id] = float4(id, 1.0);
}

[numthreads(8, 1, 1)]
void CSRead(uint3 id : SV_DispatchThreadID)
{
    // A texel centre, past both corners, and half way between two slices.
    static const float3 k_at[4] = {float3(3.5, 2.5, 1.5) / 4.0, float3(2.0, 2.0, 2.0), float3(-1.0, -1.0, -1.0),
                                   float3(0.5, 0.5, 1.0) / 4.0};
    if (id.x < 4)
    {
        g_result[uint2(id.x, 0)] = g_source.SampleLevel(g_ibl_sampler, k_at[id.x], 0.0);
    }
}
)";

SharedPtr<ComputePipelineEntry> volume_pipeline(const char* entry)
{
    ShaderCompilerOptions opts;
    opts.stages[0]    = {GRIShaderStage::Compute, entry};
    opts.count        = 1;
    const auto shader = ShaderCache::get().get_or_compile(k_volume_shader, "_volume", GRIShaderStage::Compute, opts);
    REQUIRE(shader);
    return Renderer::get_material_factory().get_or_create_compute(shader);
}

Math::Vec4f half4(const Vector<uint8_t>& pixels, uint32_t index)
{
    __fp16 value[4];
    memcpy(value, pixels.data() + index * sizeof(value), sizeof(value));
    return {static_cast<float>(value[0]), static_cast<float>(value[1]), static_cast<float>(value[2]),
            static_cast<float>(value[3])};
}

} // namespace

TEST_SUITE("Volumes")
{
    TEST_CASE("a_compute_pass_writes_a_volume_that_another_samples")
    {
        IgnisTests::init_renderer();
        const auto write = volume_pipeline("CSWrite");
        const auto read  = volume_pipeline("CSRead");

        const RGTextureDesc volume_desc{k_size, k_size, GRIPixelFormat::RGBA16Float, 1, 1, true, k_size};
        GRITexture2DDesc    result_desc;
        result_desc.width                  = 4;
        result_desc.height                 = 1;
        result_desc.format                 = GRIPixelFormat::RGBA16Float;
        result_desc.allow_unordered_access = true;
        const GRITexture2DPtr result       = RenderSystem::get_gri()->create_texture2d(result_desc);

        RGHistoryTexture history;
        GRITexture2D*    written = nullptr;
        RGBuilder        builder;
        Renderer::begin_frame(nullptr);
        const RGHistoryTextureHandles volume = builder.import_history("volume", history, volume_desc);
        const RGTextureHandle         out    = builder.import_texture("result", result.get());
        builder.write_storage_texture(volume.current);
        builder.add_compute_pass("WriteVolume",
                                 [&](const RGResources& resources, GRICommandList& cmd)
                                 {
                                     written = resources.get(volume.current);
                                     ShaderBinder binder(cmd, *write);
                                     binder.storage_texture("g_volume", written);
                                     cmd.dispatch(1, 1, 1);
                                 });
        builder.read_storage_texture(volume.current);
        builder.write_storage_texture(out);
        builder.add_compute_pass("ReadVolume",
                                 [&](const RGResources& resources, GRICommandList& cmd)
                                 {
                                     ShaderBinder binder(cmd, *read);
                                     binder.storage_texture("g_source", resources.get(volume.current));
                                     binder.storage_texture("g_result", resources.get(out));
                                     cmd.dispatch(1, 1, 1);
                                 });
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();

        Vector<uint8_t> pixels;
        RenderSystem::get_gri()->read_texture_sync(result.get(), 0, 0, pixels);
        CHECK(half4(pixels, 0) == Math::Vec4f{3.0f, 2.0f, 1.0f, 1.0f});
        CHECK(half4(pixels, 1) == Math::Vec4f{3.0f, 3.0f, 3.0f, 1.0f});
        CHECK(half4(pixels, 2) == Math::Vec4f{0.0f, 0.0f, 0.0f, 1.0f});
        CHECK(half4(pixels, 3).z == doctest::Approx(0.5f));

        // For a volume the face picks the depth slice.
        REQUIRE(written);
        RenderSystem::get_gri()->read_texture_sync(written, 2, 0, pixels);
        REQUIRE(pixels.size() == k_size * k_size * 8);
        CHECK(half4(pixels, 5) == Math::Vec4f{1.0f, 1.0f, 2.0f, 1.0f});
    }
}
