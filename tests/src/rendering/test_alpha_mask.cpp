#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Asset/AssetMaterial.h"
#include "Ignis/Rendering/Resources/MaterialFactory.h"
#include "Ignis/Rendering/Resources/PBRMaterialParams.h"
#include "Ignis/Rendering/Resources/RenderTexture2D.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"
#include "Ignis/Scene/MaterialResolver.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"

using namespace Ignis;

namespace
{

template <typename T>
GRIBufferPtr make_buffer(const T& data, GRIBufferUsage usage = GRIBufferUsage::UniformBuffer)
{
    GRIBufferDesc desc;
    desc.size  = sizeof(T);
    desc.usage = usage;
    return RenderSystem::get_gri()->create_buffer(desc, &data);
}

} // namespace

TEST_SUITE("AlphaMask")
{
    TEST_CASE("the_selection_mask_leaves_out_what_the_material_clips")
    {
        IgnisTests::init_renderer();

        ShaderCompilerOptions opts;
        opts.defines      = {{"IG_MASKED", "1"}};
        const Path source = Path(IG_ENGINE_SHADERS_DIR) / "geometry" / "selection_mask.hlsl";
        const auto vs     = ShaderCache::get().get_or_compile(source, GRIShaderStage::Vertex, opts);
        const auto ps     = ShaderCache::get().get_or_compile(source, GRIShaderStage::Pixel, opts);
        REQUIRE(vs);
        REQUIRE(ps);

        GRIDepthStencilDesc ds;
        ds.depth_test                      = false;
        ds.depth_write                     = false;
        const SharedPtr<Material> material = Renderer::get_material_factory().get_or_create(
            vs, ps, "standard_mesh", RenderTargetLayout::single(GRIPixelFormat::RGBA8Unorm, GRIPixelFormat::Unknown),
            ds, {}, {});

        // Left half see-through, right half solid.
        const uint8_t    texels[8] = {255, 255, 255, 0, 255, 255, 255, 255};
        GRITexture2DDesc tex_desc;
        tex_desc.width             = 2;
        tex_desc.height            = 1;
        tex_desc.format            = GRIPixelFormat::RGBA8Unorm;
        tex_desc.initial_data      = texels;
        tex_desc.initial_data_size = sizeof(texels);
        RenderTexture2D texture(RenderSystem::get_gri()->create_texture2d(tex_desc), 2u, 1u, tex_desc.format);

        PBRMaterialParams params;
        params.albedo_tex   = texture.get_bindless_index();
        params.alpha_cutoff = 0.5f;

        // Clockwise on screen, so it faces the camera.
        const float    vertices[4][12] = {{-1, -1, 0.5f, 0, 0, 1, 0, 1},
                                          {-1, 1, 0.5f, 0, 0, 1, 0, 0},
                                          {1, 1, 0.5f, 0, 0, 1, 1, 0},
                                          {1, -1, 0.5f, 0, 0, 1, 1, 1}};
        const uint32_t indices[6]      = {0, 1, 2, 0, 2, 3};

        GPUFrameData frame{};
        frame.view_projection = Math::Mat4f::identity();
        GPUInstanceData instance{};
        instance.world_matrix = Math::Mat4f::identity();

        const GRIBufferPtr vb            = make_buffer(vertices, GRIBufferUsage::VertexBuffer);
        const GRIBufferPtr ib            = make_buffer(indices, GRIBufferUsage::IndexBuffer);
        const GRIBufferPtr params_buffer = make_buffer(params);
        const GRIBufferPtr frame_buffer  = make_buffer(frame);
        const GRIBufferPtr instances     = make_buffer(instance);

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
        cmd.set_uniform_buffer(frame_buffer.get(), static_cast<uint32_t>(DefaultBindings::FrameData),
                               GRIShaderStage::Vertex);
        cmd.set_uniform_buffer(params_buffer.get(), static_cast<uint32_t>(DefaultBindings::MaterialArgs),
                               GRIShaderStage::Pixel);
        cmd.set_uniform_buffer(instances.get(), static_cast<uint32_t>(DefaultBindings::InstanceData),
                               GRIShaderStage::Vertex);
        cmd.set_vertex_buffer(vb.get());
        cmd.set_index_buffer(ib.get(), GRIIndexFormat::Uint32);
        cmd.draw_indexed_primitives(6, 0, 0);
        cmd.end_render_pass();
        cmd.end_frame();
        RenderSystem::submit();

        Vector<uint8_t> pixels;
        RenderSystem::get_gri()->read_texture_sync(target.get(), 0, 0, pixels);
        const auto red = [&](uint32_t x) { return pixels[(4 + x) * 4]; };
        CHECK(red(0) == 0);
        CHECK(red(3) == 255);
    }

    TEST_CASE("only_masked_materials_compile_the_clipping_variant")
    {
        MaterialDesc desc;
        CHECK(material_defines(desc) == Vector<Pair<String, String>>{{"IG_MASKED", "0"}});
        desc.alpha_mode = AlphaMode::Mask;
        CHECK(material_defines(desc) == Vector<Pair<String, String>>{{"IG_MASKED", "1"}});
    }
}
