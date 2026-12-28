#include <doctest/doctest.h>

#include <Ignis.h>
#include <Ignis/Foundation/BinaryStream.h>
#include "../support/scene.h"
#include "Assets/Thumbnails/ThumbnailRenderer.h"

#include <cstdlib>

using namespace Ignis;

namespace
{

SharedPtr<Material> make_preview_material()
{
    const GlobalEngineCache& cache = Renderer::get_global_cache();
    PBRMaterialParams        params;
    params.albedo_tex    = cache.get_default_white_idx();
    params.normal_tex    = cache.get_default_normal_idx();
    params.roughness_tex = cache.get_default_white_idx();
    params.metallic_tex  = cache.get_default_white_idx();
    params.ao_tex        = cache.get_default_white_idx();
    params.emissive_tex  = cache.get_default_black_idx();
    GRIBufferDesc desc;
    desc.size  = sizeof(PBRMaterialParams);
    desc.usage = GRIBufferUsage::UniformBuffer;

    GRIDepthStencilDesc depth;
    depth.depth_test  = true;
    depth.depth_write = true;
    GRIRasterDesc raster;
    raster.cull_mode = GRICullMode::Back;
    return Renderer::get_material_factory().create_with_params(
        cache.get_pbr_vs(), cache.get_pbr_ps(), "standard_mesh",
        RenderTargetLayout::single(GRIPixelFormat::RGBA8Unorm, GRIPixelFormat::Depth32Float), depth, raster, {}, false,
        RenderSystem::get_gri()->create_buffer(desc, &params));
}

} // namespace

TEST_CASE("a mesh thumbnail matches its stored image")
{
    IgnisTests::init_renderer();
    ThumbnailRenderer thumbnails;
    thumbnails.init();
    const SharedPtr<Material> material = make_preview_material();

    GRITexture2DDesc desc;
    desc.width               = 80;
    desc.height              = 80;
    desc.format              = GRIPixelFormat::RGBA8Unorm;
    const GRITexture2DPtr rt = RenderSystem::get_gri()->create_texture2d(desc);

    ThumbnailRenderRequest request;
    request.mesh      = thumbnails.get_sphere_mesh();
    request.material  = material.get();
    request.output_rt = rt.get();
    thumbnails.enqueue(request);
    thumbnails.flush();

    Vector<uint8_t> pixels;
    RenderSystem::get_gri()->read_texture_sync(rt.get(), 0, 0, pixels);
    thumbnails.shutdown();

    const Path file = Path(IG_TEST_DATA_DIR) / "frames" / "thumbnail_sphere.rgba";
    if (std::getenv("IG_RECORD_FRAMES"))
    {
        BinaryWriter(file).write_bytes(pixels.data(), pixels.size());
    }
    BinaryReader reader(file);
    REQUIRE_MESSAGE(reader.is_open(), "no stored frame at " << file.string());
    REQUIRE(reader.get_size() == pixels.size());
    Vector<uint8_t> stored(pixels.size());
    reader.read_bytes(stored.data(), stored.size());

    uint32_t differing = 0;
    for (size_t i = 0; i < stored.size(); ++i)
    {
        differing += std::abs(int(stored[i]) - int(pixels[i])) > 2;
    }
    CHECK(differing <= 8);
}

TEST_CASE("one flush takes any number of queued thumbnails")
{
    IgnisTests::init_renderer();
    ThumbnailRenderer thumbnails;
    thumbnails.init();
    const SharedPtr<Material> material = make_preview_material();

    Vector<GRITexture2DPtr> targets;
    for (int i = 0; i < 40; ++i)
    {
        targets.push_back(ThumbnailRenderer::create_target());
        thumbnails.enqueue(
            {.mesh = thumbnails.get_sphere_mesh(), .material = material.get(), .output_rt = targets.back().get()});
    }
    thumbnails.flush();

    Vector<uint8_t> first, last;
    RenderSystem::get_gri()->read_texture_sync(targets.front().get(), 0, 0, first);
    RenderSystem::get_gri()->read_texture_sync(targets.back().get(), 0, 0, last);
    CHECK(first == last);
    thumbnails.shutdown();
}
