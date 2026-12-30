#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "../support/atmosphere.h"
#include "Ignis/Rendering/Modules/Atmosphere/SkySettings.h"
#include "Ignis/Rendering/Modules/Atmosphere/AtmosphereModule.h"

using namespace Ignis;

namespace
{

constexpr uint32_t k_slices = 32;

struct Air
{
    Scene            scene;
    Entity           sun;
    SceneExtractor   extractor;
    SceneRenderer    renderer;
    SceneView        view;
    CameraData       camera;
    AtmosphereParams params;

    // A level camera a metre up, looking along +z, unless another is given.
    explicit Air(float scale, Math::Vec3f toward_sun = {1.0f, 0.5f, 0.2f}, float far_clip = 1.0e6f)
    {
        IgnisTests::init_renderer();
        scene.create_entity("sky").add_component<SkyComponent>().aerial_perspective_scale = scale;
        sun                                                                               = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>().intensity = Photometry::legacy_lux(4.0f);
        IgnisTests::aim(sun, Math::normalized(toward_sun) * -1.0f);
        look({0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 1.0f}, far_clip);
        view.resize(64, 64);
    }

    void look(Math::Vec3f eye, Math::Vec3f target, float far_clip)
    {
        camera = CameraData::from_matrices(Math::look_at(eye, target, Math::Vec3f{0.0f, 1.0f, 0.0f}),
                                           Math::perspective_reversed(0.7854f, 1.0f, 0.1f, far_clip), eye);
    }

    IgnisTests::Image frame()
    {
        extractor.prepare(scene);
        Renderer::begin_frame(nullptr);
        RGBuilder          builder;
        const RenderScene& rs = extractor.extract(scene, camera);
        REQUIRE(rs.settings.get<SkySettings>().atmosphere);
        params = *rs.settings.get<SkySettings>().atmosphere;
        renderer.render_post(view, renderer.render_scene(view, rs, builder), builder);
        builder.execute(RenderSystem::get_command_list());
        Renderer::end_frame();

        IgnisTests::Image image;
        image.size = 64;
        RenderSystem::get_gri()->read_texture_sync(view.get_output(), 0, 0, image.bgra);
        return image;
    }

    const AtmosphereState& state()
    {
        return IgnisTests::atmosphere_of(view);
    }
};

Math::Vec3f volume_texel(GRITexture2D* volume, uint32_t x, uint32_t y, uint32_t z)
{
    Vector<uint8_t> bytes;
    RenderSystem::get_gri()->read_texture_sync(volume, z, 0, bytes);
    const auto* values = reinterpret_cast<const __fp16*>(bytes.data()) + (y * k_slices + x) * 4;
    return {values[0], values[1], values[2]};
}

// The direction of a column of the volume, for the level camera above.
Math::Vec3f column_direction(uint32_t x, uint32_t y)
{
    const float half = Math::tan(0.5f * 0.7854f);
    const float u    = static_cast<float>(x) / (k_slices - 1);
    const float v    = static_cast<float>(y) / (k_slices - 1);
    return Math::normalized(Math::Vec3f{(2.0f * u - 1.0f) * half, (1.0f - 2.0f * v) * half, 1.0f});
}

// Height above the ground and cosine to the local zenith, both after `distance` km along a ray from `altitude`.
struct Along
{
    float altitude;
    float cos_zenith;
};

Along along(float altitude, const Math::Vec3f& direction, float distance)
{
    const Math::Vec3f origin{0.0f, k_ground_radius + altitude, 0.0f};
    const Math::Vec3f p      = origin + direction * distance;
    const float       radius = p.length();
    return {radius - k_ground_radius, p.dot(direction) / radius};
}

Math::Vec3f path_transmittance(const AtmosphereParams& air, const Math::Vec3f& direction, float distance)
{
    const float       from  = 0.001f;
    const Along       to    = along(from, direction, distance);
    const Math::Vec3f near_ = transmittance_to_space(air, from, direction.y);
    const Math::Vec3f far_  = transmittance_to_space(air, to.altitude, to.cos_zenith);
    return {near_.x / far_.x, near_.y / far_.y, near_.z / far_.z};
}

// Single scattering and the multiple scattering table, integrated much finer than the shader does.
Math::Vec3f scattered(const AtmosphereParams& air, GRITexture2D* multiscatter, const Math::Vec3f& direction,
                      float distance)
{
    constexpr int   k_steps = 1000;
    constexpr float k_pi_f  = 3.14159265f;

    Vector<uint8_t> bytes;
    RenderSystem::get_gri()->read_texture_sync(multiscatter, 0, 0, bytes);
    const auto* table = reinterpret_cast<const __fp16*>(bytes.data());
    const auto  many  = [&](float altitude, float mu_sun)
    {
        const float x  = Math::clamp((mu_sun * 0.5f + 0.5f) * 31.0f, 0.0f, 31.0f);
        const float y  = Math::clamp(altitude / (k_top_radius - k_ground_radius) * 31.0f, 0.0f, 31.0f);
        const int   x0 = static_cast<int>(x), y0 = static_cast<int>(y);
        const int   x1 = Math::min(x0 + 1, 31), y1 = Math::min(y0 + 1, 31);
        const auto  at = [&](int cx, int cy)
        {
            const __fp16* t = table + (cy * 32 + cx) * 4;
            return Math::Vec3f{static_cast<float>(t[0]), static_cast<float>(t[1]), static_cast<float>(t[2])};
        };
        const float fx = x - static_cast<float>(x0), fy = y - static_cast<float>(y0);
        return (at(x0, y0) * (1.0f - fx) + at(x1, y0) * fx) * (1.0f - fy) +
               (at(x0, y1) * (1.0f - fx) + at(x1, y1) * fx) * fy;
    };

    const float cos_theta  = direction.dot(air.sun_direction);
    const float g          = air.mie_anisotropy;
    const float rayleigh_p = 3.0f / (16.0f * k_pi_f) * (1.0f + cos_theta * cos_theta);
    const float mie_p      = 3.0f / (8.0f * k_pi_f) * ((1.0f - g * g) * (1.0f + cos_theta * cos_theta)) /
                             ((2.0f + g * g) * Math::pow(1.0f + g * g - 2.0f * g * cos_theta, 1.5f));

    const float step = distance / k_steps;
    Math::Vec3f light{0.0f, 0.0f, 0.0f};
    Math::Vec3f through{1.0f, 1.0f, 1.0f};
    for (int i = 0; i < k_steps; ++i)
    {
        const Math::Vec3f origin{0.0f, k_ground_radius + 0.001f, 0.0f};
        const Math::Vec3f p        = origin + direction * ((static_cast<float>(i) + 0.5f) * step);
        const float       radius   = p.length();
        const float       altitude = Math::max(radius - k_ground_radius, 0.0f);
        const float       mu_sun   = p.dot(air.sun_direction) / radius;
        const float       rayleigh = Math::exp(-altitude / 8.0f);
        const float       mie      = Math::exp(-altitude / 1.2f);
        const float       ozone    = Math::max(0.0f, 1.0f - Math::abs(altitude - 25.0f) / 15.0f);

        const Math::Vec3f scatter_r  = air.rayleigh_scattering * rayleigh;
        const float       scatter_m  = air.mie_scattering * mie;
        const float       haze       = (air.mie_scattering + air.mie_absorption) * mie;
        const Math::Vec3f extinction = scatter_r + air.ozone_absorption * ozone + Math::Vec3f{haze, haze, haze};

        const Math::Vec3f sun     = transmittance_to_space(air, altitude, mu_sun);
        const Math::Vec3f ms      = many(altitude, mu_sun);
        const auto        channel = [&](float sr, float e, float s, float m, float& t, float& l)
        {
            const float source = s * (sr * rayleigh_p + scatter_m * mie_p) + m * (sr + scatter_m);
            const float kept   = Math::exp(-e * step);
            l += t * source * (1.0f - kept) / Math::max(e, 1e-7f);
            t *= kept;
        };
        channel(scatter_r.x, extinction.x, sun.x, ms.x, through.x, light.x);
        channel(scatter_r.y, extinction.y, sun.y, ms.y, through.y, light.y);
        channel(scatter_r.z, extinction.z, sun.z, ms.z, through.z, light.z);
    }
    return light;
}

// A wall that reflects nothing, facing the camera, so only the air shows on it.
MaterialComponent& add_black_wall(Scene& scene, Math::Vec3f position, Math::Vec3f scale)
{
    auto& material =
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, position, scale).get_component<MaterialComponent>();
    material.albedo_colour    = {0.0f, 0.0f, 0.0f, 1.0f};
    material.metallic_factor  = 1.0f;
    material.roughness_factor = 1.0f;
    return material;
}

int apart(const Math::Vec3f& a, const Math::Vec3f& b)
{
    return static_cast<int>(std::max({Math::abs(a.x - b.x), Math::abs(a.y - b.y), Math::abs(a.z - b.z)}));
}

} // namespace

TEST_SUITE("Aerial")
{
    TEST_CASE("the_transmittance_volume_matches_the_cpu")
    {
        Air air(1.0f);
        air.frame();
        REQUIRE(air.state().aerial_transmittance);
        const float range = air.state().aerial_range * 0.001f;
        REQUIRE(range == doctest::Approx(128.0f));

        for (const uint32_t y : {4u, 15u})
        {
            for (const uint32_t z : {0u, 7u, 31u})
            {
                CAPTURE(y);
                CAPTURE(z);
                const float       distance = range * static_cast<float>(z + 1) / k_slices;
                const Math::Vec3f cpu      = path_transmittance(air.params, column_direction(10, y), distance);
                const Math::Vec3f gpu      = volume_texel(air.state().aerial_transmittance.get(), 10, y, z);
                CHECK(gpu.x == doctest::Approx(cpu.x).epsilon(0.03).scale(0.0));
                CHECK(gpu.y == doctest::Approx(cpu.y).epsilon(0.03).scale(0.0));
                CHECK(gpu.z == doctest::Approx(cpu.z).epsilon(0.03).scale(0.0));
            }
        }
    }

    TEST_CASE("the_scattering_volume_matches_a_finer_march_on_both_sides")
    {
        Air air(1.0f);
        air.frame();
        REQUIRE(air.state().aerial_scattering);
        const float range = air.state().aerial_range * 0.001f;

        for (const uint32_t x : {4u, 27u})
        {
            for (const uint32_t z : {1u, 8u, 31u})
            {
                CAPTURE(x);
                CAPTURE(z);
                const float       distance = range * static_cast<float>(z + 1) / k_slices;
                const Math::Vec3f cpu =
                    scattered(air.params, air.state().multiscatter.get(), column_direction(x, 12), distance);
                const Math::Vec3f gpu = volume_texel(air.state().aerial_scattering.get(), x, 12, z);
                CHECK(gpu.x == doctest::Approx(cpu.x).epsilon(0.06).scale(0.0));
                CHECK(gpu.y == doctest::Approx(cpu.y).epsilon(0.06).scale(0.0));
                CHECK(gpu.z == doctest::Approx(cpu.z).epsilon(0.06).scale(0.0));
            }
        }
        // The sun is to the right, and haze scatters forward.
        CHECK(volume_texel(air.state().aerial_scattering.get(), 27, 12, 8).x >
              1.1f * volume_texel(air.state().aerial_scattering.get(), 4, 12, 8).x);
    }

    TEST_CASE("a_black_wall_far_away_looks_like_the_sky_beside_it")
    {
        // The sun behind the camera, so the sky is the same on both sides of the view.
        Air air(1000.0f, {0.0f, 0.6f, -1.0f}, 200.0f);
        air.look({0.0f, 1.0f, 0.0f}, {0.0f, 1.364f, 1.0f}, 200.0f);
        add_black_wall(air.scene, {-60.0f, 37.0f, 100.0f}, {120.0f, 120.0f, 1.0f});
        const IgnisTests::Image image = air.frame();

        const Math::Vec3f wall = image.at(-0.3f, 0.0f);
        const Math::Vec3f sky  = image.at(0.3f, 0.0f);
        CAPTURE(wall.x);
        CAPTURE(wall.z);
        CAPTURE(sky.x);
        CAPTURE(sky.z);
        CHECK(apart(wall, sky) <= 10);
        CHECK(wall.z > 40.0f);
    }

    TEST_CASE("the_scale_multiplies_distance_and_zero_is_no_air")
    {
        const auto wall_at = [](float scale, float distance)
        {
            Air air(scale, {0.0f, 0.6f, -1.0f}, 40000.0f);
            add_black_wall(air.scene, {0.0f, 1.0f, distance}, {distance, distance, 1.0f});
            return air.frame().at(0.0f, 0.0f);
        };
        CHECK(wall_at(0.0f, 2000.0f) == Math::Vec3f::zero());
        const Math::Vec3f scaled = wall_at(10.0f, 2000.0f);
        CHECK(scaled.z > 20.0f);
        CHECK(apart(scaled, wall_at(1.0f, 20000.0f)) <= 4);
        // Near the camera, inside the first slice, the air thins out to nothing.
        CHECK(wall_at(1.0f, 2.0f).z <= 2.0f);
    }

    TEST_CASE("the_air_view_shows_only_what_the_air_adds")
    {
        Air air(1000.0f, {0.0f, 0.6f, -1.0f});
        IgnisTests::add_shape(air.scene, PrimitiveShape::Cube, {0.0f, 1.0f, 40.0f}, {10.0f, 10.0f, 1.0f});
        const Math::Vec3f lit  = air.frame().at(0.0f, 0.0f);
        air.view.debug_mode    = k_aerial_debug_mode;
        const Math::Vec3f far_ = air.frame().at(0.0f, 0.0f);
        CHECK(far_.z > 20.0f);
        CHECK(far_.z > far_.x);
        CHECK(apart(far_, lit) > 10);
    }

    TEST_CASE("the_pre_exposure_cancels_out")
    {
        Air air(1000.0f);
        IgnisTests::add_shape(air.scene, PrimitiveShape::Cube, {0.0f, 0.0f, 40.0f}, {10.0f, 10.0f, 1.0f});
        const IgnisTests::Image plain   = air.frame();
        air.view.pre_exposure_shift     = 3;
        const IgnisTests::Image shifted = air.frame();
        CHECK(apart(plain.at(0.0f, 0.0f), shifted.at(0.0f, 0.0f)) <= 1);
    }

    TEST_CASE("multisampling_leaves_the_air_on_a_surface_as_it_was")
    {
        const auto centre = [](uint32_t samples)
        {
            Renderer::set_msaa_samples(samples);
            Air air(1000.0f);
            IgnisTests::add_shape(air.scene, PrimitiveShape::Cube, {0.0f, 1.0f, 40.0f}, {10.0f, 10.0f, 1.0f});
            const Math::Vec3f colour = air.frame().at(0.0f, 0.0f);
            Renderer::set_msaa_samples(RendererConfig{}.msaa_samples);
            return colour;
        };
        IgnisTests::init_renderer();
        CHECK(apart(centre(1), centre(4)) <= 1);
    }
}
