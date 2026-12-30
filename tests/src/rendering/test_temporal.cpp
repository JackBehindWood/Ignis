#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/golden.h"
#include "Ignis/Rendering/Pipeline/Jitter.h"
#include "Ignis/Rendering/Modules/Resolve/ResolveModule.h"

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

double to_linear(double encoded)
{
    const double v = encoded / 255.0;
    return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

double to_encoded(double linear)
{
    return 255.0 * (linear <= 0.0031308 ? linear * 12.92 : 1.055 * std::pow(linear, 1.0 / 2.4) - 0.055);
}

// Averaged as light, which is what a camera would see.
Vector<double> box_down(const Vector<uint8_t>& large, uint32_t factor)
{
    Vector<double> out(k_size * k_size * 4, 0.0);
    for (uint32_t y = 0; y < k_size * factor; ++y)
    {
        for (uint32_t x = 0; x < k_size * factor; ++x)
        {
            for (uint32_t c = 0; c < 4; ++c)
            {
                out[((y / factor) * k_size + x / factor) * 4 + c] +=
                    to_linear(large[(y * k_size * factor + x) * 4 + c]) / double(factor * factor);
            }
        }
    }
    for (double& value : out)
    {
        value = to_encoded(value);
    }
    return out;
}

// Root mean square over the colour channels, in 255ths.
double error(const Vector<uint8_t>& image, const Vector<double>& truth)
{
    double sum = 0.0;
    for (size_t i = 0; i < truth.size(); ++i)
    {
        const double delta = i % 4 == 3 ? 0.0 : image[i] - truth[i];
        sum += delta * delta;
    }
    return std::sqrt(sum / (truth.size() * 3 / 4));
}

// Mean difference of neighbouring pixels: what blur takes away.
template <typename T>
double detail(const Vector<T>& image)
{
    double sum = 0.0;
    for (uint32_t y = 0; y + 1 < k_size; ++y)
    {
        for (uint32_t x = 0; x + 1 < k_size; ++x)
        {
            const size_t at = (y * k_size + x) * 4 + 1;
            sum += std::abs(double(image[at + 4]) - double(image[at])) +
                   std::abs(double(image[at + k_size * 4]) - double(image[at]));
        }
    }
    return sum;
}

// Pixels of a (bgra) much redder than any pixel of truth nearby.
uint32_t red_outside(const Vector<uint8_t>& a, const Vector<uint8_t>& truth)
{
    const auto redness = [](const Vector<uint8_t>& image, int x, int y)
    { return int(image[(y * k_size + x) * 4 + 2]) - int(image[(y * k_size + x) * 4 + 1]); };
    uint32_t found = 0;
    for (int y = 1; y + 1 < int(k_size); ++y)
    {
        for (int x = 1; x + 1 < int(k_size); ++x)
        {
            int near = -255;
            for (int dy = -1; dy <= 1; ++dy)
            {
                for (int dx = -1; dx <= 1; ++dx)
                {
                    near = std::max(near, redness(truth, x + dx, y + dy));
                }
            }
            found += redness(a, x, y) > near + 40;
        }
    }
    return found;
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

    TEST_CASE("a_still_image_converges_on_the_supersampled_one")
    {
        IgnisTests::init_renderer();
        const Lighting  lighting;
        const Materials materials;
        for (const uint32_t samples : {1u, 4u})
        {
            const Settings settings(ShadingPath::ForwardPlus, samples);
            Scene          scene;
            lit_scene(scene, materials);

            // Four times the pixels each way, box filtered down.
            Renderer::set_msaa_samples(1);
            const Vector<uint8_t> large = Viewer(k_size * 4).render(scene);
            const Vector<double>  truth = box_down(large, 4);
            const double          plain = error(Viewer().render(scene), truth);
            Renderer::set_msaa_samples(samples);
            const double multisampled = error(Viewer().render(scene), truth);

            Viewer viewer;
            viewer.view.temporal_aa        = true;
            const Vector<uint8_t> settled  = viewer.render(scene, 64);
            const Vector<uint8_t> next     = viewer.render(scene);
            const double          temporal = error(settled, truth);
            MESSAGE("samples " << samples << ": error none " << plain << ", msaa " << multisampled << ", taa "
                               << temporal << ", sharpness " << detail(settled) / detail(truth) << " (none "
                               << detail(Viewer().render(scene)) / detail(truth) << "), pixels still changing "
                               << pixels_apart(settled, next));
            CHECK(temporal < plain * 0.6);
            CHECK(temporal < multisampled);
            CHECK(detail(settled) > 0.85 * detail(truth));
            CHECK(pixels_apart(settled, next) < k_size * k_size / 140);
        }
    }

    TEST_CASE("nothing_trails_behind_what_moved_or_left")
    {
        IgnisTests::init_renderer();
        const Lighting  lighting;
        const Materials materials;
        for (const ShadingPath path : {ShadingPath::ForwardPlus, ShadingPath::Deferred})
        {
            const Settings settings(path, 4);
            Scene          scene;
            build_scene(scene, materials);
            Entity cube = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {-2.0f, 1.0f, -1.5f});
            cube.get_component<MaterialComponent>().albedo_colour = {1.0f, 0.05f, 0.05f, 1.0f};

            Viewer viewer;
            viewer.view.temporal_aa = true;
            viewer.render(scene, 16);
            for (int step = 1; step <= 10; ++step)
            {
                cube.get_component<TransformComponent>().position.x = -2.0f + 0.3f * step;
                viewer.render(scene);
            }
            const Vector<uint8_t> moved = viewer.render(scene, 2);
            Viewer                fresh;
            fresh.view.temporal_aa        = true;
            const Vector<uint8_t> settled = fresh.render(scene, 32);
            // The cube's red where there is no cube; its own edges are still settling.
            CHECK(red_outside(moved, settled) == 0);
            const uint32_t rested = pixels_apart(viewer.render(scene, 24), settled, 24);
            MESSAGE("after 24 frames at rest " << rested << " pixels far apart");
            CHECK(rested < k_size * k_size / 500);

            scene.destroy_entity(cube);
            const Vector<uint8_t> left = viewer.render(scene, 2);
            const Vector<uint8_t> gone = fresh.render(scene, 32);
            MESSAGE("after removal " << pixels_apart(left, gone, 24) << " pixels far apart");
            CHECK(pixels_apart(left, gone, 24) < k_size * k_size / 500);

            // A pan: the whole image moves and nothing in the scene does.
            for (int step = 1; step <= 10; ++step)
            {
                viewer.camera = IgnisTests::look_from({0.5f + 0.1f * step, 3.0f, -5.0f}, {0.1f * step, 0.6f, 0.0f});
                viewer.render(scene);
            }
            const Vector<uint8_t> panned = viewer.render(scene, 2);
            fresh.camera                 = viewer.camera;
            const Vector<uint8_t> there  = fresh.render(scene, 32);
            MESSAGE("after a pan " << pixels_apart(panned, there, 24) << " pixels far apart");
            CHECK(pixels_apart(panned, there, 24) < k_size * k_size / 200);
        }
    }

    TEST_CASE("moving_glass_does_not_smear")
    {
        IgnisTests::init_renderer();
        const Lighting  lighting;
        const Materials materials;
        const Settings  settings(ShadingPath::ForwardPlus, 1);
        Scene           scene;
        build_scene(scene, materials);
        Entity pane = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {-2.0f, 1.0f, -1.5f});
        pane.get_component<MaterialComponent>().material_id = materials.blended;

        Viewer viewer;
        viewer.view.temporal_aa = true;
        viewer.render(scene, 16);
        for (int step = 1; step <= 10; ++step)
        {
            pane.get_component<TransformComponent>().position.x = -2.0f + 0.3f * step;
            viewer.render(scene);
        }
        const Vector<uint8_t> moved = viewer.render(scene, 2);
        Viewer                fresh;
        fresh.view.temporal_aa        = true;
        const Vector<uint8_t> settled = fresh.render(scene, 32);
        MESSAGE("glass after motion " << pixels_apart(moved, settled, 24) << " pixels far apart");
        CHECK(pixels_apart(moved, settled, 24) < k_size * k_size / 100);
    }

    TEST_CASE("every_cut_starts_the_accumulation_again")
    {
        IgnisTests::init_renderer();
        const Lighting  lighting;
        const Materials materials;
        const Settings  settings(ShadingPath::ForwardPlus, 1);
        Scene           scene;
        lit_scene(scene, materials);

        Viewer viewer;
        viewer.view.temporal_aa     = true;
        const Vector<uint8_t> first = viewer.render(scene);
        const auto            again = [&](const char* what)
        {
            INFO(what);
            CHECK(pixels_apart(viewer.render(scene), first, 0) == 0);
            viewer.render(scene, 4);
        };
        viewer.render(scene, 4);

        viewer.view.reset_history();
        again("an explicit cut");

        viewer.view.temporal_aa = false;
        viewer.render(scene);
        viewer.view.temporal_aa = true;
        again("accumulation turned back on");

        Renderer::set_msaa_samples(4);
        viewer.render(scene);
        Renderer::set_msaa_samples(1);
        again("the sample count");

        // At one sample a change of path reallocates nothing.
        Renderer::set_shading_path(ShadingPath::Deferred);
        viewer.render(scene);
        Renderer::set_shading_path(ShadingPath::ForwardPlus);
        again("the shading path");

        viewer.view.debug_mode = 1;
        viewer.render(scene);
        viewer.view.debug_mode = 0;
        again("a debug view");

        viewer.view.resize(k_size / 2, k_size / 2);
        viewer.view.resize(k_size, k_size);
        again("a resize");

        scene.clear();
        lit_scene(scene, materials);
        again("another scene");
    }

    TEST_CASE("switching_it_off_leaves_the_image_as_it_was")
    {
        IgnisTests::init_renderer();
        const Lighting  lighting;
        const Materials materials;
        for (const uint32_t samples : {1u, 4u})
        {
            const Settings settings(ShadingPath::ForwardPlus, samples);
            Scene          scene;
            lit_scene(scene, materials);

            Viewer                viewer;
            const Vector<uint8_t> before = viewer.render(scene);
            viewer.view.temporal_aa      = true;
            CHECK(pixels_apart(viewer.render(scene, 4), before, 0) > 0);
            viewer.view.temporal_aa = false;
            CHECK(viewer.render(scene) == before);

            // The debug pictures of the accumulation draw something.
            viewer.view.temporal_aa = true;
            for (const uint32_t mode : {k_first_temporal_debug_mode, k_first_temporal_debug_mode + 1})
            {
                viewer.view.debug_mode = mode;
                CHECK(pixels_apart(viewer.render(scene, 3), before, 0) > k_size * k_size / 4);
            }
        }
    }

    TEST_CASE("overlays_test_against_a_depth_that_does_not_move")
    {
        IgnisTests::init_renderer();
        const Lighting  lighting;
        const Materials materials;
        Scene           scene;
        lit_scene(scene, materials);

        const auto depth_of = [](GRITexture2D* texture)
        {
            Vector<uint8_t> bytes;
            RenderSystem::get_gri()->read_texture_sync(texture, 0, 0, bytes);
            Vector<float> depth(k_size * k_size);
            std::memcpy(depth.data(), bytes.data(), depth.size() * sizeof(float));
            return depth;
        };
        for (const uint32_t samples : {1u, 4u})
        {
            for (const ShadingPath path : {ShadingPath::ForwardPlus, ShadingPath::Deferred})
            {
                const Settings settings(path, samples);
                Viewer         viewer;
                viewer.render(scene);
                const ViewState&    state = viewer.view.state();
                const Vector<float> plain =
                    depth_of(state.samples > 1 ? state.resolved_depth_rt.get() : state.depth_rt.get());

                viewer.view.temporal_aa = true;
                for (uint32_t frame = 0; frame < 4; ++frame)
                {
                    viewer.extractor.prepare(scene);
                    Renderer::begin_frame(nullptr);
                    RGBuilder                builder;
                    const SceneRenderHandles drawn = viewer.renderer.render_scene(
                        viewer.view, viewer.extractor.extract(scene, viewer.camera), builder);
                    viewer.renderer.render_post(viewer.view, drawn, builder);
                    CHECK(viewer.renderer.render_overlay_depth(viewer.view, drawn, builder).is_valid());
                    builder.execute(RenderSystem::get_command_list());
                    Renderer::end_frame();

                    const Vector<float> still = depth_of(state.overlay_depth_rt.get());
                    uint32_t            apart = 0;
                    for (size_t i = 0; i < still.size(); ++i)
                    {
                        apart += std::abs(still[i] - plain[i]) > 1e-6f;
                    }
                    CHECK(apart == 0);
                }
            }
        }
    }

    TEST_CASE("accumulated_frames_match_in_both_paths")
    {
        IgnisTests::init_renderer();
        const Lighting  lighting;
        const Materials materials;
        const Settings  settings(ShadingPath::ForwardPlus, 1);
        Scene           scene;
        lit_scene(scene, materials);

        Viewer viewer;
        viewer.view.temporal_aa       = true;
        const Vector<uint8_t> forward = viewer.render(scene, 24);
        Renderer::set_shading_path(ShadingPath::Deferred);
        const Vector<uint8_t> deferred = viewer.render(scene, 24);
        MESSAGE("paths " << pixels_apart(forward, deferred) << " pixels apart");
        CHECK(pixels_apart(forward, deferred) <= k_size * k_size / 200);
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
