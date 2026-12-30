#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Lighting/ProceduralSky.h"
#include "Ignis/Rendering/Resources/TextureCacheFile.h"
#include "Ignis/Rendering/Core/FrameUniformAllocator.h"
#include "Ignis/Rendering/Resources/RenderTexture2D.h"

using namespace Ignis;

namespace
{

GRITexture2DDesc cube_desc(uint32_t size, uint32_t mips)
{
    GRITexture2DDesc desc;
    desc.width          = size;
    desc.height         = size;
    desc.num_mip_levels = mips;
    desc.format         = GRIPixelFormat::RGBA8Unorm;
    desc.is_cubemap     = true;
    return desc;
}

// A cube whose +Y face is green and whose other faces are red.
GRITexture2DPtr make_marked_cube()
{
    const GRITexture2DDesc desc = cube_desc(4, 1);
    GRITexture2DPtr        cube = RenderSystem::get_gri()->create_cubemap(desc);
    for (uint32_t face = 0; face < 6; ++face)
    {
        Vector<uint8_t> pixels;
        for (int i = 0; i < 16; ++i)
        {
            const uint8_t texel[4] = {uint8_t(face == 2 ? 0 : 255), uint8_t(face == 2 ? 255 : 0), 0, 255};
            pixels.insert(pixels.end(), texel, texel + 4);
        }
        RenderSystem::get_gri()->update_texture(cube.get(), face, 0, pixels.data(), pixels.size());
    }
    return cube;
}

} // namespace

TEST_SUITE("Environment")
{
    TEST_CASE("every_face_and_mip_survives_the_cache_file")
    {
        IgnisTests::init_gpu();
        const Path             file = IgnisTests::make_temp_dir("texture_cache") / "cube.igtc";
        const GRITexture2DDesc desc = cube_desc(4, 3);
        GRITexture2DPtr        cube = RenderSystem::get_gri()->create_cubemap(desc);
        for (uint32_t mip = 0; mip < 3; ++mip)
        {
            for (uint32_t face = 0; face < 6; ++face)
            {
                const uint32_t        size = 4u >> mip;
                const Vector<uint8_t> pixels(size * size * 4, static_cast<uint8_t>(mip * 6 + face + 1));
                RenderSystem::get_gri()->update_texture(cube.get(), face, mip, pixels.data(), pixels.size());
            }
        }
        REQUIRE(save_textures(file, 7, {cube.get()}, {desc}));

        CHECK(load_textures(file, 8, {desc}).empty());
        CHECK(load_textures(file, 7, {cube_desc(8, 3)}).empty());
        const Vector<GRITexture2DPtr> loaded = load_textures(file, 7, {desc});
        REQUIRE(loaded.size() == 1);
        for (uint32_t mip = 0; mip < 3; ++mip)
        {
            for (uint32_t face = 0; face < 6; ++face)
            {
                Vector<uint8_t> pixels;
                RenderSystem::get_gri()->read_texture_sync(loaded[0].get(), face, mip, pixels);
                CHECK(pixels.front() == mip * 6 + face + 1);
                CHECK(pixels.size() == (4u >> mip) * (4u >> mip) * 4);
            }
        }
    }

    TEST_CASE("a_cube_array_keeps_each_cube_apart")
    {
        IgnisTests::init_gpu();
        GRITexture2DDesc desc = cube_desc(4, 2);
        desc.array_layers     = 3;
        GRITexture2DPtr cubes = RenderSystem::get_gri()->create_cubemap(desc);
        for (uint32_t slice = 0; slice < 18; ++slice)
        {
            const Vector<uint8_t> pixels(2 * 2 * 4, static_cast<uint8_t>(slice + 1));
            RenderSystem::get_gri()->update_texture(cubes.get(), slice, 1, pixels.data(), pixels.size());
        }
        for (uint32_t slice : {0u, 6u, 17u})
        {
            Vector<uint8_t> pixels;
            RenderSystem::get_gri()->read_texture_sync(cubes.get(), slice, 1, pixels);
            CHECK(pixels.front() == slice + 1);
        }
    }

    TEST_CASE("the_procedural_sky_is_blue_above_and_dull_below")
    {
        const Vector<float> sky    = make_procedural_sky(64, 32);
        const float*        zenith = sky.data();
        const float*        nadir  = sky.data() + (64 * 31) * 4;
        CHECK(zenith[2] > zenith[0]);
        CHECK(nadir[0] > nadir[2]);
        CHECK(zenith[2] > nadir[2]);
    }

    TEST_CASE("the_sky_pass_looks_up_when_the_camera_does")
    {
        IgnisTests::init_renderer();
        const SharedPtr<RenderTexture2D> cube =
            create_shared<RenderTexture2D>(make_marked_cube(), 4u, 4u, GRIPixelFormat::RGBA8Unorm);
        const EnvironmentMaps maps{cube, cube, cube};

        const auto centre_of_view = [&](Math::Vec3f forward, Math::Vec3f up)
        {
            GRITexture2DDesc target_desc;
            target_desc.width      = 8;
            target_desc.height     = 8;
            target_desc.format     = GRIPixelFormat::RGBA8Unorm;
            GRITexture2DPtr target = RenderSystem::get_gri()->create_texture2d(target_desc);
            target_desc.format     = GRIPixelFormat::Depth32Float;
            GRITexture2DPtr depth  = RenderSystem::get_gri()->create_texture2d(target_desc);

            const SkyCamera camera = SkyCamera::from_matrices(Math::look_at(Math::Vec3f::zero(), forward, up),
                                                              Math::perspective(0.7854f, 1.0f, 0.1f, 10.0f));

            FrameUniformAllocator uniforms;
            uniforms.init(4096);
            GRICommandList& cmd = RenderSystem::get_command_list();
            cmd.begin_frame();
            uniforms.begin_frame();
            GRIRenderPassInfo pass;
            pass.colour_targets[0].render_target           = target.get();
            pass.colour_targets[0].load_action             = GRILoadAction::Clear;
            pass.colour_targets[0].store_action            = GRIStoreAction::Store;
            pass.num_explicit_colour_targets               = 1;
            pass.depth_stencil_target.depth_stencil_target = depth.get();
            pass.depth_stencil_target.load_action          = GRILoadAction::Clear;
            pass.depth_stencil_target.clear_depth          = k_far_depth;
            REQUIRE(Renderer::get_global_cache().get_sky_material(true));
            cmd.begin_render_pass(pass);
            Renderer::draw_sky(cmd, uniforms, maps, camera, true);
            cmd.end_render_pass();
            uniforms.end_frame();
            cmd.end_frame();
            RenderSystem::submit();

            Vector<uint8_t> pixels;
            RenderSystem::get_gri()->read_texture_sync(target.get(), 0, 0, pixels);
            uniforms.shutdown();
            const size_t centre = (8 * 4 + 4) * 4;
            return Pair<uint8_t, uint8_t>{pixels[centre], pixels[centre + 1]};
        };

        const auto up = centre_of_view({0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f});
        CHECK(up.second > up.first);
        const auto ahead = centre_of_view({0.0f, 0.0f, -1.0f}, {0.0f, 1.0f, 0.0f});
        CHECK(ahead.first > ahead.second);
    }
}
