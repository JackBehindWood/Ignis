#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"

#include <numbers>
#include "../support/atmosphere.h"
#include "Ignis/Rendering/Modules/Atmosphere/AtmosphereModule.h"

using namespace Ignis;

namespace
{

constexpr uint32_t k_size  = 256;             // sixteen froxels across at least
constexpr float    k_grey  = 128.0f / 255.0f; // what the sky's cube holds
constexpr float    k_nits  = 10000.0f;
constexpr float    k_lux   = 20000.0f;
constexpr float    k_pi    = std::numbers::pi_v<float>;
constexpr float    k_slope = 0.70710678f; // of a ray pitched 45 degrees

// A sky of one brightness from every side.
struct FlatSky
{
    FlatSky()
    {
        IgnisTests::init_renderer();
        GRITexture2DDesc desc;
        desc.width = desc.height   = 4;
        desc.format                = GRIPixelFormat::RGBA8Unorm;
        desc.is_cubemap            = true;
        GRITexture2DPtr       cube = RenderSystem::get_gri()->create_cubemap(desc);
        const Vector<uint8_t> texels(16 * 4, 128);
        for (uint32_t face = 0; face < 6; ++face)
        {
            RenderSystem::get_gri()->update_texture(cube.get(), face, 0, texels.data(), texels.size());
        }
        const auto maps = create_shared<RenderTexture2D>(cube, 4u, 4u, desc.format);
        Renderer::get_global_cache().set_scene_environment({maps, maps, maps});

        constexpr uint16_t k_table[2] = {0x3C00, 0x0000}; // all of F0 and no more
        GRITexture2DDesc   lut;
        lut.width = lut.height = 1;
        lut.format             = GRIPixelFormat::RG16Float;
        lut.initial_data       = k_table;
        lut.initial_data_size  = sizeof(k_table);
        Renderer::get_global_cache().set_brdf_lut(
            create_shared<RenderTexture2D>(RenderSystem::get_gri()->create_texture2d(lut), 1u, 1u, lut.format));
    }
    ~FlatSky()
    {
        Renderer::get_global_cache().set_scene_environment({});
        Renderer::get_global_cache().set_brdf_lut(nullptr);
    }
};

void add_sky(Scene& scene, float nits = k_nits)
{
    auto& sky     = scene.create_entity("sky").add_component<SkyComponent>();
    sky.type      = SkyType::HDRI;
    sky.intensity = nits;
}

// No fog until a test asks for some.
FogComponent& add_fog(Scene& scene, float density, float falloff, float albedo, float height = 0.0f)
{
    Entity entity                                         = scene.create_entity("fog");
    entity.add_component<TransformComponent>().position.y = height;
    auto& fog                                             = entity.add_component<FogComponent>();
    fog.density                                           = density;
    fog.height_falloff                                    = falloff;
    fog.albedo                                            = {albedo, albedo, albedo};
    fog.anisotropy                                        = 0.0f;
    return fog;
}

// A metal that reflects `tint` of what reaches it and scatters nothing.
void add_box(Scene& scene, Math::Vec3f position, Math::Vec3f scale, float tint, float roughness = 1.0f)
{
    Entity box                = IgnisTests::add_shape(scene, PrimitiveShape::Cube, position, scale);
    auto&  material           = box.get_component<MaterialComponent>();
    material.metallic_factor  = 1.0f;
    material.roughness_factor = roughness;
    material.albedo_colour    = {tint, tint, tint, 1.0f};
}

CameraData looking(Math::Vec3f eye, Math::Vec3f direction)
{
    const Math::Vec3f up =
        Math::abs(direction.y) > 0.9f ? Math::Vec3f{0.0f, 0.0f, 1.0f} : Math::Vec3f{0.0f, 1.0f, 0.0f};
    return CameraData::from_matrices(Math::look_at(eye, eye + direction, up),
                                     Math::perspective_reversed(0.7854f, 1.0f, 0.1f, 1000.0f), eye);
}

// The linear scene colour.
Vector<float> draw(Scene& scene, const CameraData& camera, ShadingPath path = ShadingPath::ForwardPlus,
                   bool clustered = true)
{
    Renderer::set_msaa_samples(1);
    Renderer::set_shading_path(path);
    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;
    extractor.prepare(scene);
    view.resize(k_size, k_size);
    view.clustered_lights = clustered;
    Renderer::begin_frame(nullptr);
    RGBuilder builder;
    renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
    builder.execute(RenderSystem::get_command_list());
    Renderer::end_frame();
    Renderer::set_shading_path(ShadingPath::ForwardPlus);
    Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);

    Vector<uint8_t> bytes;
    RenderSystem::get_gri()->read_texture_sync(view.state().color_rt.get(), 0, 0, bytes);
    Vector<float> linear(bytes.size() / sizeof(__fp16));
    const auto*   halves = reinterpret_cast<const __fp16*>(bytes.data());
    for (size_t i = 0; i < linear.size(); ++i)
    {
        linear[i] = halves[i];
    }
    return linear;
}

float centre(const Vector<float>& linear)
{
    return linear[(k_size / 2 * k_size + k_size / 2) * 4];
}

// What a pixel shows of the flat sky alone, to measure the others against.
float clear_sky()
{
    Scene scene;
    add_sky(scene);
    return centre(draw(scene, looking({}, {0.0f, 0.0f, 1.0f})));
}

// Optical depth of height fog, summed finely.
float depth_of(float density, float falloff, float from_height, float rise, float from, float to)
{
    constexpr int k_steps = 2000;
    const float   step    = (to - from) / k_steps;
    float         depth   = 0.0f;
    for (int i = 0; i < k_steps; ++i)
    {
        depth += density * Math::exp(-falloff * (from_height + rise * (from + (i + 0.5f) * step))) * step;
    }
    return depth;
}

// What a light of `candela` at `position` adds through uniform isotropic fog along the first `length` metres ahead,
// falling to nothing at `radius`; `facing` is what it sends toward a direction from it.
template <typename F>
float glow_along(Math::Vec3f position, float candela, float radius, float density, float length, F facing)
{
    constexpr int k_steps = 4000;
    const float   step    = length / k_steps;
    float         sum     = 0.0f;
    for (int i = 0; i < k_steps; ++i)
    {
        const float       s       = (i + 0.5f) * step;
        const Math::Vec3f from    = Math::Vec3f{0.0f, 0.0f, s} - position;
        const float       square  = from.x * from.x + from.y * from.y + from.z * from.z;
        const float       reach   = square / (radius * radius);
        const float       window  = Math::clamp(1.0f - reach * reach, 0.0f, 1.0f);
        const float       arrives = candela * window * window / square * facing(from.normalized());
        sum += density * Math::exp(-density * s) * arrives * step;
    }
    return sum / (4.0f * k_pi);
}

// A black wall 20 m ahead, fog before it, and no light but what a test adds.
struct Dark
{
    FlatSky    flat;
    float      per_nit = clear_sky() / (k_grey * k_nits);
    Scene      scene;
    CameraData camera = looking({}, {0.0f, 0.0f, 1.0f});

    Dark()
    {
        add_sky(scene, 0.0f);
        add_box(scene, {0.0f, 0.0f, 20.5f}, {40.0f, 40.0f, 1.0f}, 0.0f);
        add_fog(scene, 0.05f, 0.0f, 0.5f);
    }
    float seen()
    {
        return centre(draw(scene, camera));
    }
};

PointLightComponent& add_lamp(Scene& scene, Math::Vec3f position, float candela)
{
    Entity lamp                                       = scene.create_entity("lamp");
    lamp.add_component<TransformComponent>().position = position;
    auto& light                                       = lamp.add_component<PointLightComponent>();
    light.intensity                                   = candela * 4.0f * k_pi;
    light.radius                                      = 30.0f;
    light.cast_shadows                                = false;
    return light;
}

// A view that accumulates over frames, as the editor's does.
struct Watcher
{
    SceneExtractor extractor;
    SceneRenderer  renderer;
    SceneView      view;

    Watcher()
    {
        // Changing it would start every history over.
        Renderer::set_msaa_samples(1);
        view.temporal_aa = true;
        view.resize(k_size, k_size);
    }
    ~Watcher()
    {
        Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);
    }

    float frame(Scene& scene, const CameraData& camera)
    {
        extractor.prepare(scene);
        Renderer::begin_frame(nullptr);
        RGBuilder builder;
        renderer.render_post(view, renderer.render_scene(view, extractor.extract(scene, camera), builder), builder);
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();

        Vector<uint8_t> bytes;
        RenderSystem::get_gri()->read_texture_sync(view.state().color_rt.get(), 0, 0, bytes);
        return reinterpret_cast<const __fp16*>(bytes.data())[(k_size / 2 * k_size + k_size / 2) * 4];
    }
};

} // namespace

TEST_SUITE("Fog")
{
    TEST_CASE("uniform_fog_dims_and_glows_by_the_distance")
    {
        const FlatSky flat;
        const float   sky = clear_sky();
        Scene         scene;
        add_sky(scene);
        add_box(scene, {0.0f, 0.0f, 20.5f}, {40.0f, 40.0f, 1.0f}, 0.0f);
        const CameraData camera = looking({}, {0.0f, 0.0f, 1.0f});
        CHECK(centre(draw(scene, camera)) < 0.01f * sky);

        FogComponent& fog = add_fog(scene, 0.05f, 0.0f, 0.5f);
        CHECK(centre(draw(scene, camera)) ==
              doctest::Approx(sky * 0.5f * (1.0f - Math::exp(-1.0f))).epsilon(0.02).scale(0.0));
        fog.start_distance = 10.0f;
        CHECK(centre(draw(scene, camera)) ==
              doctest::Approx(sky * 0.5f * (1.0f - Math::exp(-0.5f))).epsilon(0.02).scale(0.0));
        fog.ambient_scale = 0.0f;
        CHECK(centre(draw(scene, camera)) < 0.01f * sky);
    }

    TEST_CASE("fog_thins_with_height")
    {
        const FlatSky flat;
        const float   sky = clear_sky();
        Scene         scene;
        add_sky(scene);
        add_box(scene, {0.0f, -0.5f, 0.0f}, {200.0f, 1.0f, 200.0f}, 0.0f);
        add_fog(scene, 0.05f, 0.2f, 0.5f);
        const float depth = depth_of(0.05f, 0.2f, 10.0f, -k_slope, 0.0f, 10.0f / k_slope);
        CHECK(centre(draw(scene, looking({0.0f, 10.0f, 0.0f}, {0.0f, -1.0f, 1.0f}))) ==
              doctest::Approx(sky * 0.5f * (1.0f - Math::exp(-depth))).epsilon(0.02).scale(0.0));
    }

    TEST_CASE("the_sky_is_seen_through_the_fog")
    {
        const FlatSky flat;
        const float   sky = clear_sky();
        Scene         scene;
        add_sky(scene);
        FogComponent&    fog = add_fog(scene, 0.5f, 0.5f, 0.25f);
        const CameraData up  = looking({}, {0.0f, 1.0f, 0.0f});
        const float      t   = Math::exp(-1.0f);
        CHECK(centre(draw(scene, up)) == doctest::Approx(sky * (t + 0.25f * (1.0f - t))).epsilon(0.02).scale(0.0));
        // Without thinning there is no end of it, whichever way one looks.
        fog.height_falloff = 0.0f;
        CHECK(centre(draw(scene, up)) == doctest::Approx(sky * 0.25f).epsilon(0.02).scale(0.0));
        CHECK(centre(draw(scene, looking({}, {0.0f, -1.0f, 1.0f}))) ==
              doctest::Approx(sky * 0.25f).epsilon(0.02).scale(0.0));
    }

    TEST_CASE("sunlight_scatters_forward")
    {
        const FlatSky   flat;
        const float     per_nit = clear_sky() / (k_grey * k_nits); // the pre-exposure
        constexpr float k_g     = 0.6f;
        for (const float towards : {0.8f, -0.8f})
        {
            Scene scene;
            add_sky(scene, 0.0f);
            add_box(scene, {0.0f, 0.0f, 20.5f}, {40.0f, 40.0f, 1.0f}, 0.0f);
            add_fog(scene, 0.05f, 0.0f, 0.5f).anisotropy = k_g;
            Entity sun                                   = scene.create_entity("sun");
            auto&  light                                 = sun.add_component<DirectionalLightComponent>();
            light.intensity                              = k_lux;
            light.cast_shadows                           = false;
            IgnisTests::aim(sun, {0.0f, -0.6f, -towards});
            const float phase =
                (1.0f - k_g * k_g) / (4.0f * k_pi * Math::pow(1.0f + k_g * k_g - 2.0f * k_g * towards, 1.5f));
            CHECK(centre(draw(scene, looking({}, {0.0f, 0.0f, 1.0f}))) ==
                  doctest::Approx(0.5f * k_lux * per_nit * phase * (1.0f - Math::exp(-1.0f))).epsilon(0.02).scale(0.0));
        }
    }

    TEST_CASE("a_reflected_sky_is_seen_through_the_fog_too")
    {
        const FlatSky flat;
        Scene         scene;
        add_sky(scene);
        add_box(scene, {0.0f, -0.5f, 0.0f}, {200.0f, 1.0f, 200.0f}, 1.0f, 0.0f);
        const CameraData camera = looking({0.0f, 5.0f, 0.0f}, {0.0f, -1.0f, 1.0f});
        const float      clear  = centre(draw(scene, camera));
        add_fog(scene, 0.05f, 0.2f, 0.0f);
        const float to_floor = depth_of(0.05f, 0.2f, 5.0f, -k_slope, 0.0f, 5.0f / k_slope);
        const float to_sky   = 0.05f / (0.2f * k_slope);
        CHECK(centre(draw(scene, camera)) ==
              doctest::Approx(clear * Math::exp(-to_floor - to_sky)).epsilon(0.02).scale(0.0));
    }

    TEST_CASE("air_in_shadow_scatters_no_sunlight")
    {
        const FlatSky flat;
        const float   per_nit = clear_sky() / (k_grey * k_nits);
        Scene         scene;
        add_sky(scene, 0.0f);
        add_box(scene, {0.0f, 0.0f, 20.5f}, {40.0f, 40.0f, 1.0f}, 0.0f);
        add_fog(scene, 0.05f, 0.0f, 0.5f);
        Entity sun      = scene.create_entity("sun");
        auto&  light    = sun.add_component<DirectionalLightComponent>();
        light.intensity = k_lux;
        IgnisTests::aim(sun, {0.0f, -1.0f, 0.0f});
        // What the air between two distances along the view sends, all of it lit.
        const float phase = 1.0f / (4.0f * k_pi);
        const auto  lit   = [&](float from, float to)
        { return 0.5f * k_lux * per_nit * phase * (Math::exp(-0.05f * from) - Math::exp(-0.05f * to)); };
        const CameraData camera = looking({}, {0.0f, 0.0f, 1.0f});
        CHECK(centre(draw(scene, camera)) == doctest::Approx(lit(0.0f, 20.0f)).epsilon(0.02).scale(0.0));

        // A roof out of sight over the nearer half of the way.
        add_box(scene, {0.0f, 6.0f, 5.0f}, {30.0f, 0.5f, 10.0f}, 0.5f);
        CHECK(centre(draw(scene, camera)) == doctest::Approx(lit(10.0f, 20.0f)).epsilon(0.06).scale(0.0));
    }

    TEST_CASE("the_far_fog_carries_on_from_the_near_one")
    {
        const FlatSky flat;
        const float   sky = clear_sky();
        Scene         scene;
        add_sky(scene);
        add_box(scene, {0.0f, 0.0f, 100.5f}, {200.0f, 200.0f, 1.0f}, 0.0f);
        FogComponent&    fog    = add_fog(scene, 0.01f, 0.0f, 0.5f);
        const CameraData camera = looking({}, {0.0f, 0.0f, 1.0f});
        for (const float reach : {16.0f, 64.0f, 512.0f})
        {
            fog.volumetric_distance = reach;
            CHECK(centre(draw(scene, camera)) ==
                  doctest::Approx(sky * 0.5f * (1.0f - Math::exp(-1.0f))).epsilon(0.02).scale(0.0));
        }
    }

    TEST_CASE("a_lamp_glows_in_the_fog")
    {
        Dark                 dark;
        const Math::Vec3f    at{0.0f, 3.0f, 10.0f};
        PointLightComponent& lamp = add_lamp(dark.scene, at, 5000.0f);
        const float          want =
            0.5f * dark.per_nit * glow_along(at, 5000.0f, 30.0f, 0.05f, 20.0f, [](Math::Vec3f) { return 1.0f; });
        CHECK(dark.seen() == doctest::Approx(want).epsilon(0.05).scale(0.0));
        lamp.volumetric_intensity = 2.0f;
        CHECK(dark.seen() == doctest::Approx(2.0f * want).epsilon(0.05).scale(0.0));
        lamp.volumetric_intensity = 0.0f;
        CHECK(dark.seen() < 0.01f * want);
    }

    TEST_CASE("a_lamp_behind_a_roof_does_not_glow_under_it")
    {
        Dark                 dark;
        PointLightComponent& lamp = add_lamp(dark.scene, {0.0f, 8.0f, 10.0f}, 20000.0f);
        lamp.cast_shadows         = true;
        const float open          = dark.seen();
        add_box(dark.scene, {0.0f, 6.0f, 10.0f}, {30.0f, 0.5f, 30.0f}, 0.0f);
        CHECK(dark.seen() < 0.05f * open);
    }

    TEST_CASE("a_rectangle_light_glows_only_on_the_side_it_faces")
    {
        Dark   dark;
        Entity panel       = dark.scene.create_entity("panel");
        auto&  transform   = panel.add_component<TransformComponent>();
        transform.position = {0.0f, 4.0f, 10.0f};
        transform.scale    = {0.5f, 1.0f, 0.5f};
        auto& light        = panel.add_component<RectLightComponent>();
        light.intensity    = 5000.0f * k_pi; // 5000 candela straight out
        light.radius       = 30.0f;
        light.cast_shadows = false;
        const Math::Vec3f at{0.0f, 4.0f, 10.0f};
        const float       want =
            0.5f * dark.per_nit *
            glow_along(at, 5000.0f, 30.0f, 0.05f, 20.0f, [](Math::Vec3f out) { return Math::max(-out.y, 0.0f); });
        CHECK(dark.seen() == doctest::Approx(want).epsilon(0.05).scale(0.0));
        IgnisTests::aim(panel, {0.0f, 1.0f, 0.0f});
        CHECK(dark.seen() < 0.01f * want);
    }

    TEST_CASE("clusters_miss_no_light_in_the_fog")
    {
        Dark dark;
        for (int i = 0; i < 60; ++i)
        {
            const float x                                  = static_cast<float>(i % 5 - 2) * 2.0f;
            const float y                                  = static_cast<float>(i % 3 - 1) * 2.0f;
            const float z                                  = 2.0f + static_cast<float>(i) * 0.3f;
            add_lamp(dark.scene, {x, y, z}, 200.0f).radius = 4.0f;
        }
        const Vector<float> listed = draw(dark.scene, dark.camera, ShadingPath::ForwardPlus, true);
        const Vector<float> every  = draw(dark.scene, dark.camera, ShadingPath::ForwardPlus, false);
        size_t              apart  = 0;
        for (size_t i = 0; i < every.size(); ++i)
        {
            apart += Math::abs(listed[i] - every[i]) > 0.01f * Math::max(every[i], 0.01f) ? 1 : 0;
        }
        CHECK(centre(every) > 0.0f);
        CHECK(apart == 0);
    }

    TEST_CASE("fog_light_fades_over_frames_and_a_cut_forgets_it")
    {
        Dark                 dark;
        const Math::Vec3f    at{0.0f, 3.0f, 10.0f};
        PointLightComponent& lamp = add_lamp(dark.scene, at, 5000.0f);
        const float          want =
            0.5f * dark.per_nit * glow_along(at, 5000.0f, 30.0f, 0.05f, 20.0f, [](Math::Vec3f) { return 1.0f; });
        Watcher watcher;
        float   seen = 0.0f;
        for (int i = 0; i < 24; ++i)
        {
            seen = watcher.frame(dark.scene, dark.camera);
        }
        // Jittered samples add up to what the closed sum says.
        CHECK(seen == doctest::Approx(want).epsilon(0.05).scale(0.0));

        lamp.volumetric_intensity = 0.0f;
        const float trail         = watcher.frame(dark.scene, dark.camera);
        CHECK(trail > 0.75f * seen);
        CHECK(trail < 0.95f * seen);
        for (int i = 0; i < 40; ++i)
        {
            seen = watcher.frame(dark.scene, dark.camera);
        }
        CHECK(seen < 0.03f * want);

        lamp.volumetric_intensity = 1.0f;
        for (int i = 0; i < 8; ++i)
        {
            watcher.frame(dark.scene, dark.camera);
        }
        lamp.volumetric_intensity = 0.0f;
        watcher.view.reset_history();
        CHECK(watcher.frame(dark.scene, dark.camera) < 0.03f * want);
    }

    TEST_CASE("quality_sets_how_finely_fog_is_sampled")
    {
        Dark              dark;
        const Math::Vec3f at{0.0f, 3.0f, 10.0f};
        add_lamp(dark.scene, at, 5000.0f);
        const float want =
            0.5f * dark.per_nit * glow_along(at, 5000.0f, 30.0f, 0.05f, 20.0f, [](Math::Vec3f) { return 1.0f; });
        Watcher watcher;
        for (const auto& [quality, tile, slices] :
             {std::tuple{VolumetricQuality::Low, 24u, 48u}, std::tuple{VolumetricQuality::High, 16u, 64u},
              std::tuple{VolumetricQuality::Ultra, 12u, 96u}})
        {
            watcher.view.volumetric_quality = quality;
            float seen                      = 0.0f;
            for (int i = 0; i < 24; ++i)
            {
                seen = watcher.frame(dark.scene, dark.camera);
            }
            const RGTextureDesc& froxels = IgnisTests::fog_history_of(watcher.view).desc();
            CHECK(froxels.width == (k_size + tile - 1) / tile);
            CHECK(froxels.depth == slices);
            CHECK(seen == doctest::Approx(want).epsilon(0.08).scale(0.0));
        }
    }

    TEST_CASE("the_fog_view_shows_the_fog_alone")
    {
        Dark dark;
        add_lamp(dark.scene, {0.0f, 3.0f, 10.0f}, 5000.0f);
        Watcher     watcher;
        const float lit         = watcher.frame(dark.scene, dark.camera);
        watcher.view.debug_mode = k_fog_debug_mode;
        const float glow        = watcher.frame(dark.scene, dark.camera);
        // The view's display curve lifts it well above the lit frame's value.
        CHECK(glow > 2.0f * lit);
        for (auto [handle, fog] : dark.scene.registry().view<FogComponent>().each())
        {
            fog.density = 0.0f;
        }
        CHECK(watcher.frame(dark.scene, dark.camera) < 0.001f);
    }

    TEST_CASE("a_screen_reflection_is_not_fogged_twice")
    {
        const FlatSky flat;
        const float   sky = clear_sky();
        Scene         scene;
        add_sky(scene);
        scene.create_entity("ssr").add_component<ScreenSpaceReflectionsComponent>();
        add_box(scene, {0.0f, -0.5f, 0.0f}, {20.0f, 1.0f, 20.0f}, 1.0f, 0.0f);
        // A glowing wall the floor mirrors.
        add_box(scene, {0.0f, 1.0f, 6.5f}, {8.0f, 2.0f, 1.0f}, 0.0f);
        for (auto [handle, material, transform] : scene.registry().view<MaterialComponent, TransformComponent>().each())
        {
            if (transform.position.z > 1.0f)
            {
                material.emissive_colour = {1.0f, 1.0f, 1.0f, 1.0f};
            }
        }
        const CameraData camera  = looking({0.0f, 1.0f, 0.0f}, Math::Vec3f{0.0f, -0.25f, 1.0f}.normalized());
        const auto       settled = [&]
        {
            Watcher watcher;
            float   seen = 0.0f;
            for (int i = 0; i < 8; ++i)
            {
                seen = watcher.frame(scene, camera);
            }
            return seen;
        };
        const float clear = settled();
        REQUIRE(clear > sky * 1.5f); // the wall, not the sky
        add_fog(scene, 0.1f, 0.0f, 0.5f);
        const float t = Math::exp(-0.1f * Math::Vec3f{0.0f, 1.0f, 4.0f}.length());
        CHECK(settled() == doctest::Approx(clear * t + 0.5f * sky * (1.0f - t)).epsilon(0.04).scale(0.0));
    }

    TEST_CASE("no_density_is_no_fog")
    {
        const FlatSky flat;
        Scene         scene;
        add_sky(scene);
        add_box(scene, {0.0f, -1.5f, 6.0f}, {4.0f, 1.0f, 4.0f}, 0.7f);
        const CameraData    camera = looking({0.0f, 1.0f, 0.0f}, {0.0f, -0.3f, 1.0f});
        const Vector<float> clear  = draw(scene, camera);
        add_fog(scene, 0.0f, 0.0f, 1.0f);
        CHECK(draw(scene, camera) == clear);
    }

    TEST_CASE("both_paths_put_the_same_fog_in_front_of_everything")
    {
        const FlatSky flat;
        Scene         scene;
        add_sky(scene);
        add_box(scene, {0.0f, -0.5f, 0.0f}, {200.0f, 1.0f, 200.0f}, 0.6f, 0.4f);
        add_box(scene, {-1.0f, 0.5f, 8.0f}, {1.0f, 1.0f, 1.0f}, 0.8f);
        Entity glowing = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {1.5f, 0.5f, 10.0f});
        glowing.get_component<MaterialComponent>().emissive_colour = {0.2f, 0.4f, 0.1f, 1.0f};
        const CameraData    camera                                 = looking({0.0f, 2.0f, 0.0f}, {0.0f, -0.2f, 1.0f});
        const Vector<float> clear                                  = draw(scene, camera);
        add_fog(scene, 0.08f, 0.1f, 0.8f);
        const Vector<float> forward  = draw(scene, camera, ShadingPath::ForwardPlus);
        const Vector<float> deferred = draw(scene, camera, ShadingPath::Deferred);
        size_t              changed  = 0;
        size_t              apart    = 0;
        for (size_t i = 0; i < forward.size(); ++i)
        {
            changed += Math::abs(forward[i] - clear[i]) > 0.02f * clear[i] ? 1 : 0;
            apart += Math::abs(forward[i] - deferred[i]) > 0.02f * Math::max(forward[i], 0.01f) ? 1 : 0;
        }
        CHECK(changed > forward.size() / 3);
        CHECK(apart < forward.size() / 100);
    }
}
