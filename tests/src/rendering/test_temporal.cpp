#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/golden.h"
#include "Ignis/Rendering/Pipeline/Jitter.h"

#include <cstdlib>
#include <cstring>

using namespace Ignis;
using namespace IgnisTests::Golden;

namespace
{

// One view kept across frames and setting changes, as the editor keeps its own.
struct Viewer
{
    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;
    CameraData     camera = IgnisTests::look_from({0.5f, 3.0f, -5.0f}, {0.0f, 0.6f, 0.0f});

    explicit Viewer(uint32_t size = k_size)
    {
        view.resize(size, size);
    }

    Vector<uint8_t> render(Scene& scene, uint32_t frames = 1)
    {
        for (uint32_t i = 0; i < frames; ++i)
        {
            extractor.prepare(scene);
            Renderer::begin_frame(nullptr);
            RGBuilder builder;
            renderer.render_tonemap(view, renderer.render_scene(view, extractor.extract(scene, camera), builder),
                                    builder);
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

uint32_t pixels_apart(const Vector<uint8_t>& a, const Vector<uint8_t>& b, int tolerance = 2)
{
    uint32_t apart = 0;
    for (size_t i = 0; i < a.size(); i += 4)
    {
        apart += std::abs(int(a[i]) - int(b[i])) > tolerance || std::abs(int(a[i + 1]) - int(b[i + 1])) > tolerance ||
                 std::abs(int(a[i + 2]) - int(b[i + 2])) > tolerance;
    }
    return apart;
}

struct Texel
{
    float x, y, depth, written;
};

// The velocity target at a pixel.
Texel velocity_at(SceneView& view, uint32_t x, uint32_t y)
{
    Vector<uint8_t> bytes;
    RenderSystem::get_gri()->read_texture_sync(view.state().velocity_rt.get(), 0, 0, bytes);
    __fp16 values[4];
    std::memcpy(values, bytes.data() + (y * view.state().width + x) * sizeof(values), sizeof(values));
    return {values[0], values[1], values[2], values[3]};
}

// A cube seen face on, its near face 4.5 from the camera.
void check_velocity(float scale_x, bool masked)
{
    const Materials materials;
    Scene           scene;
    Entity cube = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 0.0f, 0.0f}, {scale_x, 1.0f, 1.0f});
    if (masked)
    {
        cube.get_component<MaterialComponent>().material_id = materials.masked;
    }

    Viewer viewer;
    viewer.camera           = IgnisTests::look_from({0.0f, 0.0f, -5.0f}, {0.0f, 0.0f, 0.0f});
    viewer.view.temporal_aa = true;
    viewer.render(scene, 2);
    const uint32_t centre = k_size / 2;
    CHECK(velocity_at(viewer.view, centre, centre).written == 0.0f);

    cube.get_component<TransformComponent>().position.x = 0.2f;
    viewer.render(scene);
    uint32_t moved = 0;
    for (uint32_t x = centre - 3; x <= centre + 3; ++x)
    {
        const Texel texel = velocity_at(viewer.view, x, centre);
        if (texel.written == 0.0f)
        {
            continue; // a hole in the cutout
        }
        ++moved;
        // The cutout is two sided, so its far face shows through the holes.
        const float distance = masked && texel.depth > 5.0f ? 5.5f : 4.5f;
        const float expected = 0.5f * viewer.camera.projection.m[0] * 0.2f / distance;
        CHECK(texel.x == doctest::Approx(expected).epsilon(0.01));
        CHECK(std::abs(texel.y) < 1e-4f);
        CHECK(texel.depth == doctest::Approx(distance).epsilon(0.01));
    }
    CHECK(moved > (masked ? 0u : 6u));
    // Background stays unwritten.
    CHECK(velocity_at(viewer.view, 2, 2).written == 0.0f);

    viewer.render(scene);
    CHECK(velocity_at(viewer.view, centre, centre).written == 0.0f);
}

void lit_scene(Scene& scene, const Materials& materials)
{
    build_scene(scene, materials);
    add_more_lights(scene);
}

} // namespace

TEST_SUITE("Temporal")
{
    TEST_CASE("jitter_stays_inside_the_pixel_and_averages_to_its_centre")
    {
        CHECK(halton(1, 2) == doctest::Approx(0.5f));
        CHECK(halton(3, 2) == doctest::Approx(0.75f));
        CHECK(halton(2, 3) == doctest::Approx(2.0f / 3.0f));

        Math::Vec2f sum{0.0f, 0.0f};
        for (uint32_t i = 0; i < k_jitter_samples; ++i)
        {
            const Math::Vec2f offset = jitter_pixels(i);
            CHECK(std::abs(offset.x) <= 0.5f);
            CHECK(std::abs(offset.y) <= 0.5f);
            sum.x += offset.x / k_jitter_samples;
            sum.y += offset.y / k_jitter_samples;
        }
        CHECK(std::abs(sum.x) < 0.05f);
        CHECK(std::abs(sum.y) < 0.05f);
        CHECK(jitter_pixels(k_jitter_samples).x == jitter_pixels(0).x);
    }

    TEST_CASE("only_what_moved_writes_its_motion")
    {
        IgnisTests::init_renderer();
        const Lighting lighting;
        for (const uint32_t samples : {1u, 4u})
        {
            for (const ShadingPath path : {ShadingPath::ForwardPlus, ShadingPath::Deferred})
            {
                const Settings settings(path, samples);
                check_velocity(1.0f, false);
                check_velocity(-1.0f, false);
                check_velocity(1.0f, true);
            }
        }
    }

    TEST_CASE("jittered_frames_light_the_same_in_both_paths")
    {
        const Settings  settings(ShadingPath::ForwardPlus, 1);
        const Lighting  lighting;
        const Materials materials;
        Scene           scene;
        lit_scene(scene, materials);

        Viewer viewer;
        viewer.view.temporal_aa = true;
        // The third jitter sample, which is off centre on both axes.
        const Vector<uint8_t> forward = viewer.render(scene, 3);
        CHECK(viewer.view.state().jitter.x != 0.0f);

        viewer.view.clustered_lights = false;
        viewer.view.reset_history();
        CHECK(pixels_apart(viewer.render(scene, 3), forward, 0) == 0);
        viewer.view.clustered_lights = true;

        Renderer::set_shading_path(ShadingPath::Deferred);
        viewer.view.reset_history();
        CHECK(pixels_apart(viewer.render(scene, 3), forward) <= k_size * k_size / 200);
    }
}
