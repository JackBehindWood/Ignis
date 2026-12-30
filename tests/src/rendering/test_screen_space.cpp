#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "../support/screen_reference.h"
#include "Ignis/Rendering/Modules/Bounce/ScreenGrid.h"
#include "Ignis/Rendering/Passes/ScreenInputs.h"
#include "Ignis/Rendering/Modules/Bounce/Pyramids.h"

#include <cstdlib>
#include <cstring>
#include "../support/bounce.h"
#include "Ignis/Rendering/Modules/Bounce/BounceModule.h"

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

// The names of the passes one more frame runs.
Vector<String> passes_run(Viewer& viewer, Scene& scene)
{
    RenderSystem::get_gri()->set_isolated_pass_timing(true);
    viewer.render(scene);
    RenderSystem::get_gri()->wait_for_frames(0);
    RenderSystem::get_gri()->set_isolated_pass_timing(false);
    Vector<String> names;
    for (const GRIPassTiming& timing : RenderSystem::get_gri()->get_pass_timings())
    {
        names.push_back(timing.name);
    }
    return names;
}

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

Vector<float> floats_of(GRITexture2D* texture, uint32_t mip)
{
    Vector<uint8_t> bytes;
    RenderSystem::get_gri()->read_texture_sync(texture, 0, mip, bytes);
    Vector<float> values(bytes.size() / 4);
    std::memcpy(values.data(), bytes.data(), values.size() * 4);
    return values;
}

// RGBA16Float texels, channel by channel.
Vector<float> halves_of(GRITexture2D* texture, uint32_t mip)
{
    Vector<uint8_t> bytes;
    RenderSystem::get_gri()->read_texture_sync(texture, 0, mip, bytes);
    Vector<float> values(bytes.size() / 2);
    for (size_t i = 0; i < values.size(); ++i)
    {
        __fp16 value;
        std::memcpy(&value, bytes.data() + i * 2, 2);
        values[i] = value;
    }
    return values;
}

// The next level down of a `width` by `height` image; an odd size leaves its last row and column to the last texel.
template <typename Combine>
Vector<float> halved(const Vector<float>& source, uint32_t width, uint32_t height, uint32_t channels, Combine combine)
{
    const uint32_t w = std::max(width / 2, 1u), h = std::max(height / 2, 1u);
    Vector<float>  out(size_t(w) * h * channels);
    for (uint32_t y = 0; y < h; ++y)
    {
        for (uint32_t x = 0; x < w; ++x)
        {
            const uint32_t last_x = x + 1 == w ? width - 1 : 2 * x + 1;
            const uint32_t last_y = y + 1 == h ? height - 1 : 2 * y + 1;
            for (uint32_t c = 0; c < channels; ++c)
            {
                Vector<float> texels;
                for (uint32_t sy = 2 * y; sy <= last_y; ++sy)
                {
                    for (uint32_t sx = 2 * x; sx <= last_x; ++sx)
                    {
                        texels.push_back(source[(size_t(sy) * width + sx) * channels + c]);
                    }
                }
                out[(size_t(y) * w + x) * channels + c] = combine(texels);
            }
        }
    }
    return out;
}

// Values further apart than `tolerance` of the larger, or by 0.001.
uint32_t values_apart(const Vector<float>& a, const Vector<float>& b, float tolerance)
{
    uint32_t apart = 0;
    for (size_t i = 0; i < a.size(); ++i)
    {
        apart += std::abs(a[i] - b[i]) > std::max(std::max(std::abs(a[i]), std::abs(b[i])) * tolerance, 0.001f);
    }
    return apart;
}

constexpr float k_radius = 1.0f;

// Visibility and bent normal as the last frame found them.
struct Found
{
    Vector<float>       visibility;
    Vector<Math::Vec3f> bent;
    Vector<uint8_t>     surface;
};

Found found_by(SceneView& view)
{
    const Vector<float> indirect = halves_of(IgnisTests::bounce_of(view).screen_indirect_rt.get(), 0);
    Vector<uint8_t>     bytes;
    RenderSystem::get_gri()->read_texture_sync(IgnisTests::bounce_of(view).screen_bent_rt.get(), 0, 0, bytes);
    Found found;
    for (size_t i = 0; i < bytes.size() / 4; ++i)
    {
        uint32_t packed = 0;
        std::memcpy(&packed, bytes.data() + i * 4, 4);
        const auto channel = [&](int shift) { return float((packed >> shift) & 1023u) / 1023.0f * 2.0f - 1.0f; };
        found.visibility.push_back(indirect[i * 4 + 3]);
        found.bent.push_back({channel(0), channel(10), channel(20)});
        found.surface.push_back((packed >> 30) != 0);
    }
    return found;
}

// Boxes as both the renderer and the reference know them.
Vector<IgnisTests::Box> open_box()
{
    return {{{0.0f, -0.1f, 0.0f}, {8.0f, 0.2f, 8.0f}},
            {{0.0f, 0.75f, 1.1f}, {2.4f, 1.5f, 0.2f}},
            {{-1.1f, 0.75f, 0.0f}, {0.2f, 1.5f, 2.0f}},
            {{1.1f, 0.75f, 0.0f}, {0.2f, 1.5f, 2.0f}}};
}

void add_to(Scene& scene, const Vector<IgnisTests::Box>& boxes)
{
    for (const IgnisTests::Box& box : boxes)
    {
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, box.centre, box.size);
    }
}

struct Error
{
    float rmse = 0.0f;
    float bias = 0.0f;
    float bent = 0.0f; // mean angle between bent normals, degrees
};

// Against the reference, over the surfaces the camera sees.
Error error_of(const Found& found, const Vector<IgnisTests::Box>& boxes, const CameraData& camera)
{
    Error    error;
    uint32_t count = 0;
    for (uint32_t y = 2; y < k_size - 2; y += 3)
    {
        for (uint32_t x = 2; x < k_size - 2; x += 3)
        {
            const IgnisTests::Surface surface = IgnisTests::surface_at(boxes, camera, x, y, k_size);
            const size_t              at      = size_t(y) * k_size + x;
            if (!surface.found || !found.surface[at])
            {
                continue;
            }
            const IgnisTests::Openness open = IgnisTests::openness(boxes, surface, k_radius, 512);
            const float                off  = found.visibility[at] - open.visibility;
            error.rmse += off * off;
            error.bias += off;
            error.bent += std::acos(Math::clamp(Math::dot(Math::normalized(found.bent[at]), open.bent), -1.0f, 1.0f));
            ++count;
        }
    }
    REQUIRE(count > 200);
    error.rmse = std::sqrt(error.rmse / float(count));
    error.bias /= float(count);
    error.bent *= 57.29578f / float(count);
    return error;
}

// A view whose frames are traced finely enough to stand for the method itself.
void converge(Viewer& viewer)
{
    viewer.view.temporal_aa   = false;
    viewer.view.screen_slices = 64;
    viewer.view.screen_steps  = 32;
    viewer.view.screen_filter = false;
}

void add_bounce(Scene& scene)
{
    scene.create_entity("gi").add_component<ScreenSpaceGIComponent>();
}

// A cube that glows white and reflects nothing.
Entity add_emitter(Scene& scene, const IgnisTests::Box& box)
{
    Entity entity             = IgnisTests::add_shape(scene, PrimitiveShape::Cube, box.centre, box.size);
    auto&  material           = entity.get_component<MaterialComponent>();
    material.albedo_colour    = {0.0f, 0.0f, 0.0f, 1.0f};
    material.emissive_colour  = {1.0f, 1.0f, 1.0f, 1.0f};
    material.roughness_factor = 1.0f;
    return entity;
}

// Six faces of one value, standing in for the sky's maps.
EnvironmentMaps uniform_environment()
{
    static constexpr auto k_white = []
    {
        Array<uint8_t, 6 * 4> texels{};
        for (uint8_t& texel : texels)
        {
            texel = 255;
        }
        return texels;
    }();
    GRITexture2DDesc desc;
    desc.width             = 1;
    desc.height            = 1;
    desc.format            = GRIPixelFormat::RGBA8Unorm;
    desc.is_cubemap        = true;
    desc.initial_data      = k_white.data();
    desc.initial_data_size = sizeof(k_white);
    const auto cube =
        create_shared<RenderTexture2D>(RenderSystem::get_gri()->create_cubemap(desc), 1, 1, GRIPixelFormat::RGBA8Unorm);
    return {cube, cube, cube};
}

// The bounced light as the last frame holds it, as a share of what a surface of the emitter's radiance sends.
Vector<float> bounce_shares(SceneView& view, float nits)
{
    const Vector<float> indirect = halves_of(IgnisTests::bounce_of(view).screen_indirect_rt.get(), 0);
    Vector<float>       shares;
    for (size_t i = 0; i < indirect.size(); i += 4)
    {
        shares.push_back(indirect[i] / (nits * view.state().pre_exposure));
    }
    return shares;
}

void add_reflections(Scene& scene)
{
    scene.create_entity("ssr").add_component<ScreenSpaceReflectionsComponent>();
}

// Reflects everything by its Fresnel term. Tests bake no table, so environment specular would be nothing.
SharedPtr<RenderTexture2D> flat_brdf()
{
    static constexpr uint16_t k_one_zero[2] = {0x3C00, 0};
    GRITexture2DDesc          desc;
    desc.width             = 1;
    desc.height            = 1;
    desc.format            = GRIPixelFormat::RG16Float;
    desc.initial_data      = k_one_zero;
    desc.initial_data_size = sizeof(k_one_zero);
    return create_shared<RenderTexture2D>(RenderSystem::get_gri()->create_texture2d(desc), 1, 1,
                                          GRIPixelFormat::RG16Float);
}

void add_even_sky(Scene& scene)
{
    Renderer::get_global_cache().set_brdf_lut(flat_brdf());
    Renderer::get_global_cache().set_scene_environment(uniform_environment());
    auto& sky     = scene.create_entity("sky").add_component<SkyComponent>();
    sky.type      = SkyType::HDRI;
    sky.intensity = Photometry::k_legacy_scale;
}

// How much a signal changes from frame to frame on a still view, and how bright it is.
struct Steadiness
{
    double noise = 0.0;
    double mean  = 0.0;
};

Steadiness steadiness_of(Viewer& viewer, Scene& scene, const std::function<Vector<float>()>& read, size_t channels)
{
    constexpr int  k_frames = 64;
    Vector<double> sum, square;
    for (int frame = 0; frame < k_frames; ++frame)
    {
        viewer.render(scene);
        const Vector<float> now = read();
        sum.resize(now.size());
        square.resize(now.size());
        for (size_t i = 0; i < now.size(); ++i)
        {
            sum[i] += now[i];
            square[i] += double(now[i]) * now[i];
        }
    }
    double total = 0.0, change = 0.0;
    size_t count = 0;
    for (size_t i = 0; i < sum.size(); ++i)
    {
        if (i % channels != 3)
        {
            const double mean = sum[i] / k_frames;
            total += mean;
            change += std::sqrt(std::max(square[i] / k_frames - mean * mean, 0.0));
            ++count;
        }
    }
    return {change / total, total / double(count)};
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

    TEST_CASE("the_depth_pyramid_holds_the_closest_depth_under_each_texel")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Scene          scene;
        add_boxes(scene);
        add_reflections(scene);
        Viewer viewer;
        // Odd sizes, whose last texels cover three.
        constexpr uint32_t k_width = 131, k_height = 97;
        viewer.view.resize(k_width, k_height);
        viewer.render(scene, 2);

        ViewState&       state  = viewer.view.state();
        BounceViewState& bounce = IgnisTests::bounce_of(viewer.view);
        REQUIRE(bounce.depth_pyramid_rt);
        Vector<float> expected = floats_of(state.depth_rt.get(), 0);
        REQUIRE(expected.size() == size_t(k_width) * k_height);
        CHECK(floats_of(bounce.depth_pyramid_rt.get(), 0) == expected);
        uint32_t width = k_width, height = k_height;
        for (uint32_t mip = 1; mip < pyramid_levels(k_width, k_height); ++mip)
        {
            INFO("mip " << mip);
            expected = halved(expected, width, height, 1, [](const Vector<float>& texels)
                              { return *std::max_element(texels.begin(), texels.end()); });
            width    = std::max(width / 2, 1u);
            height   = std::max(height / 2, 1u);
            CHECK(floats_of(bounce.depth_pyramid_rt.get(), mip) == expected);
        }
    }

    TEST_CASE("the_colour_pyramid_holds_the_last_lit_frame_at_this_frames_exposure")
    {
        for (const uint32_t samples : {1u, 4u})
        {
            INFO("samples " << samples);
            const Settings settings(ShadingPath::ForwardPlus, samples);
            Scene          scene;
            add_boxes(scene);
            // Reflections read the last frame and, with no BRDF table here, leave it unchanged; bounce light would not.
            add_reflections(scene);
            Entity sun = scene.create_entity("sun");
            sun.add_component<DirectionalLightComponent>();
            IgnisTests::aim(sun, {0.3f, -1.0f, 0.4f});
            Viewer viewer;
            viewer.view.temporal_aa = false;
            viewer.render(scene, 3);
            ViewState&       state  = viewer.view.state();
            BounceViewState& bounce = IgnisTests::bounce_of(viewer.view);
            REQUIRE(bounce.colour_pyramid_rt);

            // A still scene: the frame before is the frame now, whatever pre-exposure each is stored at.
            const Vector<float> before     = halves_of(bounce.colour_pyramid_rt.get(), 0);
            viewer.view.pre_exposure_shift = 1;
            viewer.render(scene);
            Vector<float> scaled = before;
            for (size_t i = 0; i < scaled.size(); ++i)
            {
                scaled[i] *= i % 4 == 3 ? 1.0f : 2.0f;
            }
            const Vector<float> after = halves_of(bounce.colour_pyramid_rt.get(), 0);
            CHECK(*std::max_element(before.begin(), before.end()) > 0.0f);
            CHECK(values_apart(after, scaled, 0.01f) == 0);
            if (samples == 1)
            {
                viewer.render(scene);
                CHECK(values_apart(halves_of(bounce.colour_pyramid_rt.get(), 0), halves_of(state.color_rt.get(), 0),
                                   0.01f) == 0);
            }

            Vector<float> expected = halves_of(bounce.colour_pyramid_rt.get(), 0);
            uint32_t      width = k_size, height = k_size;
            for (uint32_t mip = 1; mip < pyramid_levels(k_size, k_size); ++mip)
            {
                INFO("mip " << mip);
                expected = halved(expected, width, height, 4,
                                  [](const Vector<float>& texels)
                                  {
                                      float sum = 0.0f;
                                      for (const float texel : texels)
                                      {
                                          sum += texel;
                                      }
                                      return sum / static_cast<float>(texels.size());
                                  });
                width /= 2;
                height /= 2;
                CHECK(values_apart(halves_of(bounce.colour_pyramid_rt.get(), mip), expected, 0.01f) == 0);
                expected = halves_of(bounce.colour_pyramid_rt.get(), mip);
            }

            viewer.view.reset_history();
            viewer.render(scene);
            const Vector<float> cut = halves_of(bounce.colour_pyramid_rt.get(), 0);
            for (size_t i = 0; i < cut.size(); ++i)
            {
                REQUIRE(cut[i] == (i % 4 == 3 ? 1.0f : 0.0f));
            }
        }
    }

    TEST_CASE("isolated_pass_timing_times_each_pass_alone")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Scene          scene;
        add_boxes(scene);
        add_ambient_occlusion(scene);
        Viewer viewer;
        viewer.render(scene, 2);
        const Vector<String> names = passes_run(viewer, scene);
        CHECK(std::count(names.begin(), names.end(), "AmbientMarch") == 1);
        CHECK(RenderSystem::get_gri()->get_frame_milliseconds() > 0.0f);
    }

    TEST_CASE("only_the_pyramids_and_history_something_reads_are_built")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        struct Wanted
        {
            bool occlusion, bounce, reflections;
            bool depth, colour;
        };
        for (const Wanted wanted : {Wanted{true, false, false, false, false}, Wanted{true, true, false, false, true},
                                    Wanted{false, false, true, true, true}})
        {
            Scene scene;
            add_boxes(scene);
            if (wanted.occlusion)
            {
                add_ambient_occlusion(scene);
            }
            if (wanted.bounce)
            {
                add_bounce(scene);
            }
            if (wanted.reflections)
            {
                add_reflections(scene);
            }
            Viewer viewer;
            viewer.view.temporal_aa = false;
            viewer.render(scene, 2);
            const Vector<String> names = passes_run(viewer, scene);
            const auto           ran   = [&](const char* name)
            { return std::find(names.begin(), names.end(), name) != names.end(); };
            CHECK(ran("DepthPyramid") == wanted.depth);
            CHECK(ran("ColourPyramid") == wanted.colour);
            CHECK(ran("ColourHistory") == wanted.colour);
        }
    }

    TEST_CASE("a_flat_floor_is_fully_open_from_any_height")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Scene          scene;
        add_to(scene, {{{0.0f, -0.1f, 0.0f}, {60.0f, 0.2f, 60.0f}}});
        add_ambient_occlusion(scene);
        const CameraData cameras[] = {IgnisTests::look_from({0.0f, 6.0f, -0.5f}, {0.0f, 0.0f, 0.0f}),
                                      IgnisTests::look_from({0.3f, 0.4f, -8.0f}, {0.0f, 0.0f, 0.0f})};
        for (const CameraData& camera : cameras)
        {
            Viewer viewer;
            viewer.view.temporal_aa = false;
            viewer.camera           = camera;
            viewer.render(scene, 2);
            const Found found = found_by(viewer.view);
            float       least = 1.0f;
            uint32_t    count = 0;
            for (size_t i = 0; i < found.visibility.size(); ++i)
            {
                if (found.surface[i])
                {
                    least = std::min(least, found.visibility[i]);
                    ++count;
                }
            }
            CHECK(count > k_size * k_size / 3);
            CHECK(least > 0.98f);
        }
    }

    TEST_CASE("occlusion_and_bent_normals_match_a_ray_traced_reference")
    {
        const Settings                settings(ShadingPath::ForwardPlus, 1);
        const Vector<IgnisTests::Box> boxes = open_box();
        Scene                         scene;
        add_to(scene, boxes);
        add_ambient_occlusion(scene);
        Viewer viewer;
        viewer.camera = IgnisTests::look_from({0.3f, 3.2f, -3.6f}, {0.0f, 0.3f, 0.2f});

        viewer.view.temporal_aa = false;
        viewer.render(scene, 2);
        const Error one_frame = error_of(found_by(viewer.view), boxes, viewer.camera);
        converge(viewer);
        viewer.render(scene, 2);
        const Error converged = error_of(found_by(viewer.view), boxes, viewer.camera);
        MESSAGE("one frame: rmse " << one_frame.rmse << " bias " << one_frame.bias << " bent " << one_frame.bent);
        MESSAGE("converged: rmse " << converged.rmse << " bias " << converged.bias << " bent " << converged.bent);
        CHECK(converged.rmse < 0.045f);
        CHECK(converged.bent < 3.0f);
        CHECK(one_frame.rmse < 0.12f);
    }

    TEST_CASE("occlusion_dims_the_sky_and_nothing_else")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        for (const ShadingPath path : {ShadingPath::ForwardPlus, ShadingPath::Deferred})
        {
            INFO("path " << int(path));
            Renderer::set_shading_path(path);
            Scene scene;
            add_to(scene, open_box());
            Entity sun = scene.create_entity("sun");
            sun.add_component<DirectionalLightComponent>();
            IgnisTests::aim(sun, {0.3f, -1.0f, 0.4f});
            Viewer viewer;
            viewer.view.temporal_aa     = false;
            const Vector<uint8_t> plain = viewer.render(scene, 2);
            add_ambient_occlusion(scene);
            // No sky in this scene, and direct light is left alone.
            CHECK(viewer.render(scene, 2) == plain);
        }
    }

    TEST_CASE("occlusion_darkens_sky_lit_creases_and_leaves_open_floor")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        for (const ShadingPath path : {ShadingPath::ForwardPlus, ShadingPath::Deferred})
        {
            INFO("path " << int(path));
            Renderer::set_shading_path(path);
            Scene scene;
            add_to(scene, open_box());
            scene.create_entity("sky").add_component<SkyComponent>().type = SkyType::Atmosphere;
            Entity sun                                                    = scene.create_entity("sun");
            sun.add_component<DirectionalLightComponent>();
            IgnisTests::aim(sun, {0.3f, -1.0f, 0.4f});
            Viewer viewer;
            viewer.camera               = IgnisTests::look_from({0.3f, 3.2f, -3.6f}, {0.0f, 0.3f, 0.2f});
            viewer.view.temporal_aa     = false;
            const Vector<uint8_t> plain = viewer.render(scene, 8);
            add_ambient_occlusion(scene);
            const Vector<uint8_t> occluded = viewer.render(scene, 8);
            uint32_t              darker = 0, lighter = 0;
            for (size_t i = 0; i < plain.size(); i += 4)
            {
                const int change =
                    int(occluded[i]) + occluded[i + 1] + occluded[i + 2] - plain[i] - plain[i + 1] - plain[i + 2];
                darker += change < -6;
                lighter += change > 12;
            }
            CHECK(darker > k_size * k_size / 40);
            CHECK(lighter < k_size * k_size / 100);
        }
    }

    TEST_CASE("accumulated_occlusion_is_closer_to_the_reference_than_one_frame")
    {
        const Settings                settings(ShadingPath::ForwardPlus, 1);
        const Vector<IgnisTests::Box> boxes = open_box();
        Scene                         scene;
        add_to(scene, boxes);
        add_ambient_occlusion(scene);
        Viewer viewer;
        viewer.camera           = IgnisTests::look_from({0.3f, 3.2f, -3.6f}, {0.0f, 0.3f, 0.2f});
        viewer.view.temporal_aa = false;
        viewer.render(scene);
        const Error first = error_of(found_by(viewer.view), boxes, viewer.camera);
        viewer.render(scene, 47);
        const Found before = found_by(viewer.view);
        const Error many   = error_of(before, boxes, viewer.camera);
        viewer.render(scene);
        const Found after = found_by(viewer.view);
        float       boil  = 0.0f;
        for (size_t i = 0; i < after.visibility.size(); ++i)
        {
            boil += std::abs(after.visibility[i] - before.visibility[i]);
        }
        boil /= float(after.visibility.size());
        MESSAGE("first " << first.rmse << " after 48 " << many.rmse << " bent " << many.bent << " boil " << boil);
        CHECK(many.rmse < first.rmse);
        CHECK(many.rmse < 0.06f);
        CHECK(boil < 0.01f);
    }

    TEST_CASE("a_moved_occluder_is_not_trailed_and_a_cut_starts_afresh")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Scene          scene;
        add_to(scene, {{{0.0f, -0.1f, 0.0f}, {8.0f, 0.2f, 8.0f}}});
        Entity box = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {-1.0f, 0.5f, 0.0f});
        add_ambient_occlusion(scene);
        Viewer viewer;
        viewer.camera           = IgnisTests::look_from({0.0f, 4.0f, -4.0f}, {0.0f, 0.0f, 0.0f});
        viewer.view.temporal_aa = false;
        viewer.render(scene, 32);

        box.get_component<TransformComponent>().position = {1.0f, 0.5f, 0.0f};
        viewer.render(scene, 8);
        const Found moved = found_by(viewer.view);
        // The same frames of noise, without the old position ever seen.
        Viewer still;
        still.camera           = viewer.camera;
        still.view.temporal_aa = false;
        still.render(scene, 40);
        const Found settled = found_by(still.view);
        float       worst = 0.0f, mean = 0.0f;
        uint32_t    off = 0;
        for (size_t i = 0; i < moved.visibility.size(); ++i)
        {
            const float change = std::abs(moved.visibility[i] - settled.visibility[i]);
            mean += change;
            worst = std::max(worst, change);
            off += change > 0.15f;
        }
        mean /= float(moved.visibility.size());
        MESSAGE("after moving: mean " << mean << " worst " << worst << " off " << off);
        CHECK(mean < 0.015f);
        CHECK(off < k_size * k_size / 100);

        viewer.view.reset_history();
        viewer.render(scene);
        Viewer first;
        first.camera           = viewer.camera;
        first.view.temporal_aa = false;
        first.render(scene);
        CHECK(found_by(viewer.view).visibility == found_by(first.view).visibility);
    }

    TEST_CASE("history_follows_the_camera")
    {
        const Settings                settings(ShadingPath::ForwardPlus, 1);
        const Vector<IgnisTests::Box> boxes = open_box();
        Scene                         scene;
        add_to(scene, boxes);
        add_ambient_occlusion(scene);
        Viewer viewer;
        viewer.camera           = IgnisTests::look_from({0.3f, 3.2f, -3.6f}, {0.0f, 0.3f, 0.2f});
        viewer.view.temporal_aa = false;
        viewer.render(scene, 32);
        const Error still = error_of(found_by(viewer.view), boxes, viewer.camera);
        for (uint32_t step = 1; step <= 8; ++step)
        {
            viewer.camera = IgnisTests::look_from({0.3f + 0.05f * float(step), 3.2f, -3.6f}, {0.0f, 0.3f, 0.2f});
            viewer.render(scene);
        }
        const Error moving = error_of(found_by(viewer.view), boxes, viewer.camera);
        viewer.view.reset_history();
        viewer.render(scene);
        const Error cut = error_of(found_by(viewer.view), boxes, viewer.camera);
        MESSAGE("still " << still.rmse << " moving " << moving.rmse << " after a cut " << cut.rmse);
        CHECK(moving.rmse < 0.07f); // between the measured 0.066 and the 0.072 of ignoring motion
        CHECK(moving.rmse < cut.rmse);
    }

    TEST_CASE("an_emitter_lights_the_floor_as_a_ray_traced_reference_says")
    {
        const Settings                settings(ShadingPath::ForwardPlus, 1);
        const IgnisTests::Box         emitter{{0.0f, 0.6f, 0.8f}, {1.2f, 1.2f, 0.4f}};
        const Vector<IgnisTests::Box> boxes{{{0.0f, -0.1f, 0.0f}, {8.0f, 0.2f, 8.0f}}, emitter};
        Scene                         scene;
        add_to(scene, {boxes[0]});
        const Entity glowing = add_emitter(scene, emitter);
        const float  nits    = glowing.get_component<MaterialComponent>().emissive_intensity;
        add_bounce(scene);
        Viewer viewer;
        viewer.camera           = IgnisTests::look_from({0.4f, 2.6f, -3.2f}, {0.0f, 0.2f, 0.2f});
        viewer.view.temporal_aa = false;
        viewer.render(scene, 48);
        const Vector<float> shares = bounce_shares(viewer.view, nits);

        float    rmse = 0.0f, found = 0.0f, expected = 0.0f;
        uint32_t count = 0;
        for (uint32_t y = 2; y < k_size - 2; y += 3)
        {
            for (uint32_t x = 2; x < k_size - 2; x += 3)
            {
                const IgnisTests::Surface surface = IgnisTests::surface_at(boxes, viewer.camera, x, y, k_size);
                // The floor in front, which sees the face the camera sees.
                if (!surface.found || surface.normal.y < 0.5f || surface.position.y > 0.01f ||
                    surface.position.z > 0.5f)
                {
                    continue;
                }
                const float share = IgnisTests::share_of(boxes, emitter, surface, 4.0f);
                const float have  = shares[size_t(y) * k_size + x];
                rmse += (have - share) * (have - share);
                found += have;
                expected += share;
                ++count;
            }
        }
        REQUIRE(count > 200);
        rmse = std::sqrt(rmse / float(count));
        MESSAGE("bounce rmse " << rmse << " mean " << found / float(count) << " against " << expected / float(count));
        CHECK(expected > 0.02f * float(count));
        CHECK(found == doctest::Approx(expected).epsilon(0.2));
        CHECK(rmse < 0.025f);
    }

    TEST_CASE("a_closed_room_under_an_even_sky_is_never_brighter_than_the_sky_lights_it")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Renderer::get_global_cache().set_scene_environment(uniform_environment());
        Scene scene;
        add_to(scene, {{{0.0f, -0.1f, 0.0f}, {4.0f, 0.2f, 4.0f}},
                       {{0.0f, 1.5f, 2.0f}, {4.0f, 3.0f, 0.2f}},
                       {{-2.0f, 1.5f, 0.0f}, {0.2f, 3.0f, 4.0f}},
                       {{2.0f, 1.5f, 0.0f}, {0.2f, 3.0f, 4.0f}},
                       {{0.0f, 3.0f, 0.0f}, {4.0f, 0.2f, 4.0f}}});
        for (const auto [entity, material] : scene.registry().view<MaterialComponent>().each())
        {
            material.albedo_colour = {0.6f, 0.6f, 0.6f, 1.0f};
        }
        auto& sky     = scene.create_entity("sky").add_component<SkyComponent>();
        sky.type      = SkyType::HDRI;
        sky.intensity = Photometry::k_legacy_scale;
        Viewer viewer;
        viewer.camera              = IgnisTests::look_from({0.0f, 1.5f, -5.0f}, {0.0f, 1.2f, 0.0f});
        viewer.view.temporal_aa    = false;
        const Vector<uint8_t> open = viewer.render(scene, 2);
        add_bounce(scene);
        const Vector<uint8_t> early    = viewer.render(scene, 60);
        const Vector<uint8_t> late     = viewer.render(scene, 140);
        uint32_t              brighter = 0, darker = 0;
        float                 drift = 0.0f;
        for (size_t i = 0; i < open.size(); i += 4)
        {
            brighter += late[i + 1] > open[i + 1] + 3;
            darker += late[i + 1] + 8 < open[i + 1];
            drift += float(late[i + 1]) - float(early[i + 1]);
        }
        drift /= float(open.size() / 4);
        Renderer::get_global_cache().set_scene_environment({});
        MESSAGE("brighter " << brighter << " darker " << darker << " drift " << drift);
        CHECK(darker > k_size * k_size / 20);
        CHECK(brighter < k_size * k_size / 200);
        CHECK(std::abs(drift) < 0.5f);
    }

    TEST_CASE("bounce_from_a_small_emitter_holds_still")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Scene          scene;
        add_to(scene, {{{0.0f, -0.1f, 0.0f}, {8.0f, 0.2f, 8.0f}}, {{0.0f, 1.5f, 2.0f}, {8.0f, 3.0f, 0.2f}}});
        const Entity glowing = add_emitter(scene, {{0.0f, 0.6f, 0.8f}, {0.15f, 0.15f, 0.15f}});
        const float  nits    = glowing.get_component<MaterialComponent>().emissive_intensity;
        add_bounce(scene);
        Viewer viewer;
        viewer.camera           = IgnisTests::look_from({0.4f, 2.6f, -3.2f}, {0.0f, 0.2f, 0.2f});
        viewer.view.temporal_aa = false;
        viewer.render(scene, 48);

        constexpr int  k_frames = 64;
        Vector<double> sum, square;
        for (int frame = 0; frame < k_frames; ++frame)
        {
            viewer.render(scene);
            const Vector<float> shares = bounce_shares(viewer.view, nits);
            sum.resize(shares.size());
            square.resize(shares.size());
            for (size_t i = 0; i < shares.size(); ++i)
            {
                sum[i] += shares[i];
                square[i] += double(shares[i]) * shares[i];
            }
        }
        double total = 0.0, change = 0.0;
        for (size_t i = 0; i < sum.size(); ++i)
        {
            const double mean = sum[i] / k_frames;
            total += mean;
            change += std::sqrt(std::max(square[i] / k_frames - mean * mean, 0.0));
        }
        MESSAGE("flicker " << change / total);
        CHECK(change / total < 0.105); // 0.09 measured; a narrow four frame clamp gives 0.12
    }

    TEST_CASE("screen_debug_views_keep_their_history_under_temporal_aa")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Scene          scene;
        add_to(scene, open_box());
        add_emitter(scene, {{0.0f, 0.4f, 0.4f}, {0.4f, 0.4f, 0.4f}});
        add_bounce(scene);
        Viewer viewer;
        viewer.view.temporal_aa = true;
        // Bounce light reads the last frame, and the history length counts them.
        for (const uint32_t mode : {k_first_screen_debug_mode + 2, k_first_screen_debug_mode + 5})
        {
            INFO("mode " << mode);
            viewer.view.debug_mode      = mode;
            const Vector<uint8_t> shown = viewer.render(scene, 40);
            uint32_t              found = 0;
            for (size_t i = 0; i < shown.size(); i += 4)
            {
                // Lit for the bounce; full, which is green without red, for the history.
                found += mode == k_first_screen_debug_mode + 2 ? shown[i] + shown[i + 1] + shown[i + 2] > 30
                                                               : shown[i + 1] > 200 && shown[i + 2] < 80;
            }
            MESSAGE("found " << found);
            CHECK(found > k_size * k_size / 10);
        }
    }

    TEST_CASE("screen_debug_views_are_not_jittered")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Scene          scene;
        add_to(scene, open_box());
        add_ambient_occlusion(scene);
        Viewer viewer;
        viewer.view.temporal_aa        = true;
        viewer.view.debug_mode         = k_last_screen_debug_mode; // normals and roughness, which hold no noise
        const Vector<uint8_t> previous = viewer.render(scene, 4);
        CHECK(viewer.render(scene) == previous);
    }

    TEST_CASE("rough_reflections_of_a_small_emitter_hold_still")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Scene          scene;
        Entity floor = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
        floor.get_component<MaterialComponent>().metallic_factor  = 1.0f;
        floor.get_component<MaterialComponent>().roughness_factor = 0.5f;
        add_emitter(scene, {{0.0f, 0.6f, 1.5f}, {0.4f, 0.4f, 0.4f}});
        add_reflections(scene);
        flat_brdf();
        add_even_sky(scene);
        Viewer viewer;
        viewer.camera           = IgnisTests::look_from({0.4f, 2.6f, -3.2f}, {0.0f, 0.2f, 0.2f});
        viewer.view.temporal_aa = false;
        viewer.render(scene, 160);

        constexpr int  k_frames = 64;
        Vector<double> sum, square;
        for (int frame = 0; frame < k_frames; ++frame)
        {
            viewer.render(scene);
            const Vector<float> now = halves_of(IgnisTests::bounce_of(viewer.view).screen_specular_rt.get(), 0);
            sum.resize(now.size());
            square.resize(now.size());
            for (size_t i = 0; i < now.size(); ++i)
            {
                sum[i] += now[i];
                square[i] += double(now[i]) * now[i];
            }
        }
        double total = 0.0, change = 0.0;
        for (size_t i = 0; i < sum.size(); ++i)
        {
            // Colour only: alpha is the confidence.
            if (i % 4 != 3)
            {
                const double mean = sum[i] / k_frames;
                total += mean;
                change += std::sqrt(std::max(square[i] / k_frames - mean * mean, 0.0));
            }
        }
        MESSAGE("flicker " << change / total);
        CHECK(change / total < 0.1); // 0.05 measured; with no blur left after 32 frames 0.14
    }

    // Sharing rays among neighbours must not change what is found on average, however many of them miss.
    TEST_CASE("neighbour_reuse_keeps_the_brightness_of_rough_reflections")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        for (const float rough : {0.2f, 0.3f, 0.5f})
        {
            Scene  scene;
            Entity floor =
                IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
            floor.get_component<MaterialComponent>().metallic_factor  = 1.0f;
            floor.get_component<MaterialComponent>().roughness_factor = rough;
            add_emitter(scene, {{0.0f, 0.6f, 1.5f}, {0.4f, 0.4f, 0.4f}});
            add_reflections(scene);
            flat_brdf();
            add_even_sky(scene);
            const auto mean = [&](bool reuse)
            {
                Viewer viewer;
                viewer.camera             = IgnisTests::look_from({0.4f, 2.6f, -3.2f}, {0.0f, 0.2f, 0.2f});
                viewer.view.temporal_aa   = false;
                viewer.view.screen_filter = false;
                viewer.view.screen_reuse  = reuse;
                viewer.render(scene, 2);
                double total = 0.0;
                for (int frame = 0; frame < 128; ++frame)
                {
                    viewer.render(scene);
                    const Vector<float> now = halves_of(IgnisTests::bounce_of(viewer.view).screen_specular_rt.get(), 0);
                    for (size_t i = 0; i < now.size(); ++i)
                    {
                        total += i % 4 != 3 ? now[i] : 0.0f;
                    }
                }
                return total;
            };
            const double own    = mean(false);
            const double shared = mean(true);
            MESSAGE("rough " << rough << ": shared over own " << shared / own);
            CHECK(shared / own == doctest::Approx(1.0).epsilon(0.1));
        }
        Renderer::get_global_cache().set_scene_environment({});
        Renderer::get_global_cache().set_brdf_lut({});
    }

    // The traced pixel moves through its block, so at an edge it changes surface from frame to frame.
    TEST_CASE("history_survives_the_traced_pixel_crossing_edges")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Scene          scene;
        add_boxes(scene);
        add_ambient_occlusion(scene);
        Viewer viewer;
        viewer.view.debug_mode = k_first_screen_debug_mode + 5; // history length: red when just started
        viewer.render(scene, 64);

        uint32_t shown = 0, young = 0;
        for (int frame = 0; frame < 8; ++frame)
        {
            const Vector<uint8_t> image = viewer.render(scene);
            for (size_t i = 0; i < image.size(); i += 4)
            {
                const uint8_t red = std::max(image[i], image[i + 2]), green = image[i + 1];
                shown += red != 0 || green != 0;
                young += red > 2 * green;
            }
        }
        MESSAGE("young " << young << " of " << shown);
        CHECK(shown > 8 * k_size * k_size / 4);
        CHECK(young < shown / 1000);
    }

    // One table for every denoiser setting, printed rather than checked. Set IG_SCORECARD=1 to run it.
    TEST_CASE("denoiser_scorecard")
    {
        if (!std::getenv("IG_SCORECARD"))
        {
            return;
        }
        const Settings settings(ShadingPath::ForwardPlus, 1);
        const auto     still = [](Viewer& viewer)
        {
            viewer.camera           = IgnisTests::look_from({0.4f, 2.6f, -3.2f}, {0.0f, 0.2f, 0.2f});
            viewer.view.temporal_aa = false;
        };
        for (const float rough : {0.1f, 0.2f, 0.3f, 0.5f})
        {
            Scene  scene;
            Entity floor =
                IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
            floor.get_component<MaterialComponent>().metallic_factor  = 1.0f;
            floor.get_component<MaterialComponent>().roughness_factor = rough;
            Entity glowing = add_emitter(scene, {{0.0f, 0.6f, 1.5f}, {0.4f, 0.4f, 0.4f}});
            add_reflections(scene);
            flat_brdf();
            add_even_sky(scene);
            Viewer viewer;
            still(viewer);
            viewer.render(scene, 160);
            const auto read = [&] { return halves_of(IgnisTests::bounce_of(viewer.view).screen_specular_rt.get(), 0); };
            const Steadiness found = steadiness_of(viewer, scene, read, 4);

            // Switched off, against a view that never saw it lit.
            const Vector<float> before                                    = read();
            glowing.get_component<MaterialComponent>().emissive_intensity = 0.0f;
            Viewer fresh;
            still(fresh);
            fresh.render(scene, 160);
            const Vector<float> settled = halves_of(IgnisTests::bounce_of(fresh.view).screen_specular_rt.get(), 0);
            const auto          away    = [&](const Vector<float>& now)
            {
                double sum = 0.0;
                for (size_t k = 0; k < now.size(); ++k)
                {
                    sum += k % 4 != 3 ? std::abs(now[k] - settled[k]) : 0.0f;
                }
                return sum;
            };
            const double start = away(before);
            int          gone  = 1;
            for (; gone < 200; ++gone)
            {
                viewer.render(scene);
                if (away(read()) < 0.1 * start)
                {
                    break;
                }
            }
            printf("SCORE reflect %.1f noise %.3f mean %.5f off %d\n", rough, found.noise, found.mean, gone);
        }
        for (const float size : {0.15f, 0.3f, 1.2f})
        {
            Scene scene;
            add_to(scene, {{{0.0f, -0.1f, 0.0f}, {8.0f, 0.2f, 8.0f}}, {{0.0f, 1.5f, 2.0f}, {8.0f, 3.0f, 0.2f}}});
            Entity      glowing = add_emitter(scene, {{0.0f, 0.6f, 0.8f}, {size, size, size}});
            const float nits    = glowing.get_component<MaterialComponent>().emissive_intensity;
            add_bounce(scene);
            Viewer viewer;
            still(viewer);
            viewer.render(scene, 96);
            const auto       read  = [&] { return bounce_shares(viewer.view, nits); };
            const Steadiness found = steadiness_of(viewer, scene, read, 1000000);

            // Moved, against where it ends up.
            const Vector<float> before = read();
            glowing.get_component<TransformComponent>().position.x += 1.5f;
            Viewer fresh;
            still(fresh);
            fresh.render(scene, 128);
            const Vector<float> settled = bounce_shares(fresh.view, nits);
            const auto          away    = [&](const Vector<float>& now)
            {
                double sum = 0.0;
                for (size_t i = 0; i < now.size(); ++i)
                {
                    sum += std::abs(now[i] - settled[i]);
                }
                return sum;
            };
            const double start = away(before);
            int          moved = 1;
            for (; moved < 200; ++moved)
            {
                viewer.render(scene);
                if (away(read()) < 0.2 * start)
                {
                    break;
                }
            }
            viewer.render(scene, 96);
            const float lit = [&]
            {
                const Vector<float> now = read();
                return *std::max_element(now.begin(), now.end());
            }();
            glowing.get_component<MaterialComponent>().emissive_intensity = 0.0f;
            int gone                                                      = 1;
            for (; gone < 200; ++gone)
            {
                viewer.render(scene);
                const Vector<float> now = read();
                if (*std::max_element(now.begin(), now.end()) < 0.03f * lit)
                {
                    break;
                }
            }
            printf("SCORE bounce %.2f noise %.3f mean %.6f moved %d off %d\n", size, found.noise, found.mean, moved,
                   gone);
        }
    }

    TEST_CASE("an_exposure_step_does_not_disturb_the_denoised_history")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Scene          scene;
        add_to(scene, {{{0.0f, -0.1f, 0.0f}, {8.0f, 0.2f, 8.0f}}});
        const Entity glowing = add_emitter(scene, {{0.0f, 0.6f, 0.8f}, {1.2f, 1.2f, 0.4f}});
        const float  nits    = glowing.get_component<MaterialComponent>().emissive_intensity;
        add_bounce(scene);
        add_reflections(scene);
        for (const auto [entity, material] : scene.registry().view<MaterialComponent>().each())
        {
            material.roughness_factor = 0.3f;
        }
        Viewer viewer;
        viewer.camera           = IgnisTests::look_from({0.4f, 2.6f, -3.2f}, {0.0f, 0.2f, 0.2f});
        viewer.view.temporal_aa = false;
        // Totals, in scene units: the stored values divided by what they were stored at.
        const auto bounce = [&]
        {
            const Vector<float> shares = bounce_shares(viewer.view, nits);
            double              total  = 0.0;
            for (const float share : shares)
            {
                total += share;
            }
            return total;
        };
        const auto mirrored = [&]
        {
            const Vector<float> found = halves_of(IgnisTests::bounce_of(viewer.view).screen_specular_rt.get(), 0);
            double              total = 0.0;
            for (size_t i = 0; i < found.size(); i += 4)
            {
                total += found[i];
            }
            return total / viewer.view.state().pre_exposure;
        };
        viewer.render(scene, 48);
        const double lit = bounce(), shown = mirrored();
        REQUIRE(lit > 0.0);
        REQUIRE(shown > 0.0);
        viewer.view.pre_exposure_shift = 2;
        viewer.render(scene);
        CHECK(bounce() == doctest::Approx(lit).epsilon(0.1));
        CHECK(mirrored() == doctest::Approx(shown).epsilon(0.1));
    }

    TEST_CASE("an_emitter_switched_off_leaves_no_glow")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Scene          scene;
        add_to(scene, {{{0.0f, -0.1f, 0.0f}, {8.0f, 0.2f, 8.0f}}});
        Entity      glowing = add_emitter(scene, {{0.0f, 0.6f, 0.8f}, {1.2f, 1.2f, 0.4f}});
        const float nits    = glowing.get_component<MaterialComponent>().emissive_intensity;
        add_bounce(scene);
        Viewer viewer;
        viewer.camera           = IgnisTests::look_from({0.4f, 2.6f, -3.2f}, {0.0f, 0.2f, 0.2f});
        viewer.view.temporal_aa = false;
        viewer.render(scene, 32);
        const Vector<float> lit = bounce_shares(viewer.view, nits);
        CHECK(*std::max_element(lit.begin(), lit.end()) > 0.05f);

        glowing.get_component<MaterialComponent>().emissive_intensity = 0.0f;
        viewer.render(scene, 30);
        const Vector<float> after = bounce_shares(viewer.view, nits);
        CHECK(*std::max_element(after.begin(), after.end()) < 0.01f);
    }

    TEST_CASE("a_mirror_floor_shows_what_a_ray_traced_reference_says")
    {
        const Settings                settings(ShadingPath::ForwardPlus, 1);
        const IgnisTests::Box         floor{{0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f}};
        const IgnisTests::Box         emitter{{0.0f, 0.9f, 1.5f}, {1.6f, 1.0f, 0.4f}};
        const Vector<IgnisTests::Box> boxes{floor, emitter};
        Scene                         scene;
        Entity mirror = IgnisTests::add_shape(scene, PrimitiveShape::Cube, floor.centre, floor.size);
        mirror.get_component<MaterialComponent>().metallic_factor  = 1.0f;
        mirror.get_component<MaterialComponent>().roughness_factor = 0.0f;
        const Entity glowing                                       = add_emitter(scene, emitter);
        const float  nits = glowing.get_component<MaterialComponent>().emissive_intensity;
        add_reflections(scene);
        Viewer viewer;
        viewer.camera           = IgnisTests::look_from({0.3f, 2.4f, -3.4f}, {0.0f, 0.0f, 0.0f});
        viewer.view.temporal_aa = false;
        viewer.render(scene, 16);

        const Vector<float> specular = halves_of(IgnisTests::bounce_of(viewer.view).screen_specular_rt.get(), 0);
        const float         white    = nits * viewer.view.state().pre_exposure;
        uint32_t            hits = 0, hits_found = 0, misses = 0, ghosts = 0;
        for (uint32_t y = 2; y < k_size - 2; y += 2)
        {
            for (uint32_t x = 2; x < k_size - 2; x += 2)
            {
                const IgnisTests::Surface surface = IgnisTests::surface_at(boxes, viewer.camera, x, y, k_size);
                if (!surface.found || surface.normal.y < 0.5f || surface.position.y > 0.01f)
                {
                    continue;
                }
                const Math::Vec3f in = Math::normalized(surface.position - viewer.camera.position);
                const Math::Vec3f out{in.x, -in.y, in.z};
                const auto        seen = [&](float grow)
                {
                    IgnisTests::Box box = emitter;
                    box.size            = box.size + Math::Vec3f{grow, grow, grow};
                    return IgnisTests::trace({box}, surface.position + surface.normal * 0.001f, out).any();
                };
                const float found = specular[(size_t(y) * k_size + x) * 4] / white;
                // Well inside the reflection, or well outside it.
                if (seen(-0.15f))
                {
                    ++hits;
                    hits_found += found > 0.8f && found < 1.2f;
                }
                else if (!seen(0.3f))
                {
                    ++misses;
                    ghosts += found > 0.2f;
                }
            }
        }
        MESSAGE("reflections " << hits_found << " of " << hits << ", ghosts " << ghosts << " of " << misses);
        REQUIRE(hits > 100);
        CHECK(hits_found > hits * 9 / 10);
        CHECK(ghosts < misses / 50);
    }

    // Long rays need a large view: at 128 pixels none runs out of iterations.
    TEST_CASE("the_quality_settings_search_far_enough_for_long_rays")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Scene          scene;
        Entity floor = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {40.0f, 0.2f, 40.0f});
        floor.get_component<MaterialComponent>().metallic_factor  = 1.0f;
        floor.get_component<MaterialComponent>().roughness_factor = 0.0f;
        for (int x = -3; x <= 3; ++x)
        {
            IgnisTests::add_shape(scene, PrimitiveShape::Cube, {float(x) * 1.5f, 1.0f, 8.0f}, {0.4f, 2.0f, 0.4f});
        }
        add_reflections(scene);
        Viewer viewer;
        viewer.view.resize(1024, 1024);
        viewer.camera             = IgnisTests::look_from({0.3f, 0.7f, -6.0f}, {0.0f, 0.6f, 8.0f});
        viewer.view.temporal_aa   = false;
        viewer.view.screen_filter = false;
        const auto found          = [&](uint32_t iterations)
        {
            viewer.view.screen_iterations = iterations;
            viewer.view.reset_history();
            viewer.render(scene, 2);
            const Vector<float> specular = halves_of(IgnisTests::bounce_of(viewer.view).screen_specular_rt.get(), 0);
            uint32_t            hits     = 0;
            for (size_t i = 3; i < specular.size(); i += 4)
            {
                hits += specular[i] > 0.5f;
            }
            return hits;
        };
        const uint32_t all = found(256);
        MESSAGE("found " << all << ", by default " << found(0) << ", in 24 " << found(24));
        REQUIRE(all > 1000);
        CHECK(found(0) > all * 96 / 100); // 97.1% measured in 48 iterations
        CHECK(found(24) < all * 96 / 100);
    }

    TEST_CASE("surfaces_past_the_roughness_limit_are_as_without_reflections")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        for (const ShadingPath path : {ShadingPath::ForwardPlus, ShadingPath::Deferred})
        {
            INFO("path " << int(path));
            Renderer::set_shading_path(path);
            Scene scene;
            add_to(scene, open_box());
            add_even_sky(scene);
            Entity sun = scene.create_entity("sun");
            sun.add_component<DirectionalLightComponent>();
            IgnisTests::aim(sun, {0.3f, -1.0f, 0.4f});
            for (const auto [entity, material] : scene.registry().view<MaterialComponent>().each())
            {
                material.roughness_factor = 0.8f;
            }
            Viewer viewer;
            viewer.view.temporal_aa     = false;
            const Vector<uint8_t> plain = viewer.render(scene, 4);
            add_reflections(scene);
            CHECK(viewer.render(scene, 4) == plain);
            Renderer::get_global_cache().set_scene_environment({});
            Renderer::get_global_cache().set_brdf_lut({});
        }
    }

    TEST_CASE("a_reflected_box_hides_the_sky_behind_it")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        Scene          scene;
        Entity floor = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
        floor.get_component<MaterialComponent>().metallic_factor  = 1.0f;
        floor.get_component<MaterialComponent>().roughness_factor = 0.0f;
        const IgnisTests::Box box{{0.0f, 0.9f, 1.5f}, {1.6f, 1.0f, 0.4f}};
        Entity                dark = IgnisTests::add_shape(scene, PrimitiveShape::Cube, box.centre, box.size);
        dark.get_component<MaterialComponent>().albedo_colour = {0.0f, 0.0f, 0.0f, 1.0f};
        add_even_sky(scene);
        Entity sun = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, {0.3f, -1.0f, 0.4f});
        Viewer viewer;
        viewer.camera               = IgnisTests::look_from({0.3f, 2.4f, -3.4f}, {0.0f, 0.0f, 0.0f});
        viewer.view.temporal_aa     = false;
        const Vector<uint8_t> plain = viewer.render(scene, 8);
        add_reflections(scene);
        const Vector<uint8_t> traced = viewer.render(scene, 8);

        uint32_t hits = 0, darkened = 0;
        for (uint32_t y = 2; y < k_size - 2; y += 2)
        {
            for (uint32_t x = 2; x < k_size - 2; x += 2)
            {
                const IgnisTests::Surface surface = IgnisTests::surface_at(
                    {{{0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f}}, box}, viewer.camera, x, y, k_size);
                if (!surface.found || surface.normal.y < 0.5f || surface.position.y > 0.01f)
                {
                    continue;
                }
                const Math::Vec3f in    = Math::normalized(surface.position - viewer.camera.position);
                IgnisTests::Box   inner = box;
                inner.size              = inner.size - Math::Vec3f{0.15f, 0.15f, 0.15f};
                if (!IgnisTests::trace({inner}, surface.position + surface.normal * 0.001f, {in.x, -in.y, in.z}).any())
                {
                    continue;
                }
                const size_t at = (size_t(y) * k_size + x) * 4;
                ++hits;
                darkened += int(traced[at]) + traced[at + 1] + traced[at + 2] <
                            (int(plain[at]) + plain[at + 1] + plain[at + 2]) / 2;
            }
        }
        Renderer::get_global_cache().set_scene_environment({});
        Renderer::get_global_cache().set_brdf_lut({});
        MESSAGE("darkened " << darkened << " of " << hits);
        REQUIRE(hits > 100);
        CHECK(darkened > hits * 9 / 10);
    }

    // Full resolution occlusion costs four times the march for little to see.
    TEST_CASE("ultra_traces_only_reflections_at_full_resolution")
    {
        SceneView view;
        view.screen_quality = ScreenQuality::Ultra;
        CHECK(screen_sampling(view).scale == 2);
        CHECK(screen_sampling(view).reflection_scale == 1);
    }

    TEST_CASE("every_quality_level_traces_the_mirror_and_the_bounce")
    {
        const Settings settings(ShadingPath::ForwardPlus, 1);
        for (const ScreenQuality quality : {ScreenQuality::Low, ScreenQuality::High, ScreenQuality::Ultra})
        {
            INFO("quality " << int(quality));
            Scene  scene;
            Entity mirror =
                IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
            mirror.get_component<MaterialComponent>().metallic_factor  = 1.0f;
            mirror.get_component<MaterialComponent>().roughness_factor = 0.0f;
            const Entity glowing = add_emitter(scene, {{0.0f, 0.9f, 1.5f}, {1.6f, 1.0f, 0.4f}});
            const float  nits    = glowing.get_component<MaterialComponent>().emissive_intensity;
            add_reflections(scene);
            add_bounce(scene);
            Viewer viewer;
            viewer.camera              = IgnisTests::look_from({0.3f, 2.4f, -3.4f}, {0.0f, 0.0f, 0.0f});
            viewer.view.temporal_aa    = false;
            viewer.view.screen_quality = quality;
            viewer.render(scene, 16);

            const Vector<float> specular = halves_of(IgnisTests::bounce_of(viewer.view).screen_specular_rt.get(), 0);
            const float         white    = nits * viewer.view.state().pre_exposure;
            uint32_t            bright   = 0;
            for (size_t i = 0; i < specular.size(); i += 4)
            {
                bright += specular[i] > 0.8f * white;
            }
            float bounced = 0.0f;
            for (const float share : bounce_shares(viewer.view, nits))
            {
                bounced += share;
            }
            MESSAGE("bright " << bright << " bounced " << bounced);
            CHECK(bright > 400);
            CHECK(bounced > 10.0f);
        }
    }

    TEST_CASE("every_screen_debug_view_draws_and_leaves_the_frame_as_it_was")
    {
        const Settings settings(ShadingPath::ForwardPlus, 4);
        Scene          scene;
        add_to(scene, open_box());
        add_emitter(scene, {{0.0f, 0.4f, 0.4f}, {0.4f, 0.4f, 0.4f}});
        add_ambient_occlusion(scene);
        add_bounce(scene);
        add_reflections(scene);
        for (const auto [entity, material] : scene.registry().view<MaterialComponent>().each())
        {
            material.roughness_factor = 0.3f;
        }
        Viewer viewer;
        viewer.view.temporal_aa     = false;
        const Vector<uint8_t> plain = viewer.render(scene, 8);
        // The same frames again with no debug view among them, to compare with at the end.
        const uint32_t modes = k_last_screen_debug_mode - k_first_screen_debug_mode + 1;
        Viewer         control;
        control.view.temporal_aa       = false;
        const Vector<uint8_t> expected = control.render(scene, 8 + 2 * modes + 2);
        for (uint32_t mode = k_first_screen_debug_mode; mode <= k_last_screen_debug_mode; ++mode)
        {
            INFO("mode " << mode);
            viewer.view.debug_mode       = mode;
            const Vector<uint8_t> shown  = viewer.render(scene, 2);
            uint32_t              filled = 0;
            for (size_t i = 0; i < shown.size(); i += 4)
            {
                filled += shown[i] + shown[i + 1] + shown[i + 2] > 0;
            }
            CHECK(filled > shown.size() / 4 / 50);
            // Light shown at the image's exposure, not blown out.
            if (screen_debug_mode(viewer.view.debug_mode) == 3)
            {
                uint32_t white = 0;
                for (size_t i = 0; i < shown.size(); i += 4)
                {
                    white += shown[i] + shown[i + 1] + shown[i + 2] > 740;
                }
                CHECK(white < shown.size() / 4 / 4);
            }
            CHECK(shown != plain);
        }
        viewer.view.debug_mode      = 0;
        const Vector<uint8_t> after = viewer.render(scene, 2);
        uint32_t              moved = 0;
        for (size_t i = 0; i < after.size(); ++i)
        {
            moved += std::abs(int(after[i]) - int(expected[i])) > 2;
        }
        CHECK(moved < after.size() / 200);
    }
}
