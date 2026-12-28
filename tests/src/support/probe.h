#pragma once

#include "gpu.h"
#include "Ignis/Rendering/Resources/MaterialFactory.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

namespace IgnisTests
{

// Runs a pixel shader body over a small target and returns the first pixel as 0..1 RGBA.
// The source provides PSMain; the vertex shader is a full-screen triangle with a uv.
inline Ignis::Array<float, 4> probe_pixel(const Ignis::String&                                            pixel_source,
                                          const Ignis::Vector<Ignis::Pair<Ignis::String, Ignis::String>>& defines)
{
    using namespace Ignis;
    init_renderer();

    const String source = R"(
struct ProbeIn
{
    float4 position : SV_POSITION;
    float2 uv       : TEXCOORD;
};
ProbeIn VSMain(uint id : SV_VertexID)
{
    float2  uv = float2((id << 1) & 2, id & 2);
    ProbeIn o;
    o.uv       = uv;
    o.position = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.5, 1.0);
    return o;
}
)" + pixel_source;

    ShaderCompilerOptions opts;
    opts.stages[0] = {GRIShaderStage::Vertex};
    opts.stages[1] = {GRIShaderStage::Pixel};
    opts.count     = 2;
    opts.defines   = defines;
    const auto vs  = ShaderCache::get().get_or_compile(source, "_probe", GRIShaderStage::Vertex, opts);
    const auto ps  = ShaderCache::get().get_or_compile(source, "_probe", GRIShaderStage::Pixel, opts);
    REQUIRE(vs);
    REQUIRE(ps);

    GRIDepthStencilDesc ds;
    ds.depth_test  = false;
    ds.depth_write = false;
    GRIRasterDesc raster;
    raster.cull_mode    = GRICullMode::None;
    const auto material = Renderer::get_material_factory().get_or_create(vs, ps, "", GRIPixelFormat::RGBA8Unorm,
                                                                         GRIPixelFormat::Unknown, ds, raster, {});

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
    return {pixels[0] / 255.0f, pixels[1] / 255.0f, pixels[2] / 255.0f, pixels[3] / 255.0f};
}

} // namespace IgnisTests
