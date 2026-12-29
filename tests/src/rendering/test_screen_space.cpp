#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"

#include <cstdlib>
#include <cstring>

using namespace Ignis;

namespace
{

constexpr uint32_t k_size = 128;

// One view kept across frames, as the editor keeps its own.
struct Viewer
{
    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;
    CameraData     camera = IgnisTests::look_from({0.5f, 3.0f, -5.0f}, {0.0f, 0.6f, 0.0f});

    Viewer()
    {
        view.resize(k_size, k_size);
    }

    Vector<uint8_t> render(Scene& scene, uint32_t frames = 1)
    {
        for (uint32_t i = 0; i < frames; ++i)
        {
            extractor.prepare(scene);
            Renderer::begin_frame(nullptr);
            RGBuilder builder;
            renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
            builder.execute(RenderSystem::get_command_list());
            Renderer::end_frame();
        }
        Vector<uint8_t> bgra;
        RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, bgra);
        return bgra;
    }
};

// Restores the renderer's settings, which every test shares.
struct Settings
{
    Settings(ShadingPath path, uint32_t samples)
    {
        IgnisTests::init_renderer();
        Renderer::set_msaa_samples(samples);
        Renderer::set_shading_path(path);
    }
    ~Settings()
    {
        Renderer::set_shading_path(ShadingPath::ForwardPlus);
        Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);
    }
};

void add_boxes(Scene& scene)
{
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {8.0f, 0.2f, 8.0f});
    Entity cube = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {-0.8f, 0.6f, 0.0f});
    cube.get_component<TransformComponent>().rotation = Math::Quatf::from_euler({0.3f, 0.6f, 0.2f});
    IgnisTests::add_shape(scene, PrimitiveShape::Sphere, {0.9f, 0.6f, 0.3f}, {1.2f, 1.2f, 1.2f});
}

void add_ambient_occlusion(Scene& scene)
{
    scene.create_entity("ao").add_component<AmbientOcclusionComponent>();
}

struct Packed
{
    int x, y, z, w;
};

Vector<Packed> normals_of(SceneView& view)
{
    Vector<uint8_t> bytes;
    RenderSystem::get_gri()->read_texture_sync(view.state().screen_normal_rt.get(), 0, 0, bytes);
    Vector<Packed> texels(bytes.size() / 4);
    for (size_t i = 0; i < texels.size(); ++i)
    {
        uint32_t packed = 0;
        std::memcpy(&packed, bytes.data() + i * 4, 4);
        texels[i] = {int(packed & 1023u), int((packed >> 10) & 1023u), int((packed >> 20) & 1023u), int(packed >> 30)};
    }
    return texels;
}

Vector<Packed> normals_with(ShadingPath path, uint32_t samples)
{
    const Settings settings(path, samples);
    Scene          scene;
    add_boxes(scene);
    add_ambient_occlusion(scene);
    Viewer viewer;
    viewer.render(scene, 2);
    return normals_of(viewer.view);
}

// Surface texels further apart than a code value.
uint32_t texels_apart(const Vector<Packed>& a, const Vector<Packed>& b)
{
    uint32_t apart = 0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        if (a[i].w == 3 || b[i].w == 3)
        {
            continue;
        }
        apart += std::abs(a[i].x - b[i].x) > 1 || std::abs(a[i].y - b[i].y) > 1 || std::abs(a[i].z - b[i].z) > 1;
    }
    return apart;
}

uint32_t surface_texels(const Vector<Packed>& texels)
{
    uint32_t count = 0;
    for (const Packed& texel : texels)
    {
        count += texel.w != 3;
    }
    return count;
}

} // namespace

TEST_SUITE("ScreenSpace")
{
    TEST_CASE("both_paths_write_the_same_normals_and_roughness")
    {
        const Vector<Packed> deferred = normals_with(ShadingPath::Deferred, 1);
        const Vector<Packed> forward  = normals_with(ShadingPath::ForwardPlus, 1);
        const Vector<Packed> sampled  = normals_with(ShadingPath::ForwardPlus, 4);
        REQUIRE(deferred.size() == k_size * k_size);
        CHECK(surface_texels(deferred) > k_size * k_size / 3);
        CHECK(surface_texels(deferred) < k_size * k_size);
        CHECK(surface_texels(forward) == surface_texels(deferred));
        CHECK(texels_apart(forward, deferred) == 0);
        // Multisampled keeps the closest sample, which differs from the pixel's centre along edges.
        CHECK(texels_apart(sampled, deferred) < k_size * k_size / 50);
    }
}
