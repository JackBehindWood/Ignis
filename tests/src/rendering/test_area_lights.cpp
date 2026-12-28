#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Lighting/LtcTables.h"

using namespace Ignis;

namespace
{

constexpr uint32_t k_diffuse_view  = 7;
constexpr uint32_t k_specular_view = 8;

struct Rect
{
    Math::Vec3f position;
    Math::Vec3f aim       = {0.0f, -1.0f, 0.0f};
    float       width     = 2.0f;
    float       depth     = 1.0f;
    float       intensity = 8.0f;
    float       radius    = 100.0f;
};

Entity add_rect(Scene& scene, const Rect& rect)
{
    Entity light                                       = scene.create_entity("rect");
    auto&  component                                   = light.add_component<RectLightComponent>();
    component.intensity                                = Photometry::legacy_rect_lumens(rect.intensity);
    component.radius                                   = rect.radius;
    light.get_component<TransformComponent>().position = rect.position;
    light.get_component<TransformComponent>().scale    = {rect.width, 1.0f, rect.depth};
    IgnisTests::aim(light, rect.aim);
    return light;
}

struct Floor
{
    float roughness = 0.6f;
    float metallic  = 0.0f;
};
const Math::Vec3f k_albedo{0.8f, 0.6f, 0.4f}; // as authored, in sRGB

void add_floor(Scene& scene, const Floor& floor)
{
    Entity entity   = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {40.0f, 0.2f, 40.0f});
    auto&  material = entity.get_component<MaterialComponent>();
    material.albedo_colour    = {k_albedo.x, k_albedo.y, k_albedo.z, 1.0f};
    material.roughness_factor = floor.roughness;
    material.metallic_factor  = floor.metallic;
}

// The floor point under the middle pixel.
Math::Vec3f shaded(Scene& scene, Math::Vec3f point, Math::Vec3f eye, uint32_t debug_mode)
{
    return IgnisTests::render(scene, IgnisTests::look_from(eye, point), 65, debug_mode).at(0.0f, 0.0f);
}

float display(float linear)
{
    const float x      = linear;
    const float mapped = Math::clamp((x * (2.51f * x + 0.03f)) / (x * (2.43f * x + 0.59f) + 0.14f), 0.0f, 1.0f);
    return 255.0f * (mapped <= 0.0031308f ? mapped * 12.92f : 1.055f * std::pow(mapped, 1.0f / 2.4f) - 0.055f);
}

struct Lit
{
    Math::Vec3f diffuse;
    Math::Vec3f specular;
};

// The rectangle as a grid of small emitters, each shaded with the engine's Lambert and GGX.
Lit integrate(const Rect& rect, const Floor& floor, Math::Vec3f point, Math::Vec3f eye)
{
    constexpr int     k_steps = 300;
    const Math::Quat  turn    = Math::light_rotation(rect.aim);
    const Math::Vec3f u       = turn.rotate({rect.width, 0.0f, 0.0f});
    const Math::Vec3f v       = turn.rotate({0.0f, 0.0f, rect.depth});
    const Math::Vec3f facing  = Math::normalized(rect.aim);
    const Math::Vec3f normal{0.0f, 1.0f, 0.0f};
    const Math::Vec3f view  = Math::normalized(eye - point);
    const float       NdotV = Math::max(normal.dot(view), 1e-4f);
    const float       a2    = std::pow(floor.roughness, 4.0f);

    const float distance = (rect.position - point).length() / rect.radius;
    const float window   = Math::clamp(1.0f - std::pow(distance, 4.0f), 0.0f, 1.0f);
    const float radiance = rect.intensity * window * window / (rect.width * rect.depth);
    const float cell     = rect.width * rect.depth / (k_steps * k_steps);

    Lit lit{};
    for (int i = 0; i < k_steps; ++i)
    {
        for (int j = 0; j < k_steps; ++j)
        {
            const Math::Vec3f to =
                rect.position + u * ((i + 0.5f) / k_steps - 0.5f) + v * ((j + 0.5f) / k_steps - 0.5f) - point;
            const float       d2      = to.dot(to);
            const Math::Vec3f L       = Math::normalized(to);
            const float       NdotL   = normal.dot(L);
            const float       emitter = -facing.dot(L);
            if (NdotL <= 0.0f || emitter <= 0.0f)
            {
                continue;
            }
            const Math::Vec3f H       = Math::normalized(view + L);
            const float       NdotH   = Math::clamp(normal.dot(H), 0.0f, 1.0f);
            const float       fresnel = std::pow(1.0f - Math::clamp(view.dot(H), 0.0f, 1.0f), 5.0f);
            const float       denom   = NdotH * NdotH * (a2 - 1.0f) + 1.0f;
            const float       D       = a2 / Math::max(static_cast<float>(Math::pi) * denom * denom, 1e-12f);
            const float       Vis     = 0.5f / Math::max(NdotL * std::sqrt(NdotV * NdotV * (1.0f - a2) + a2) +
                                                             NdotV * std::sqrt(NdotL * NdotL * (1.0f - a2) + a2),
                                                         1e-5f);
            const float       light   = radiance * NdotL * emitter * cell / d2;
            const auto        channel = [&](float albedo, float& diffuse, float& specular)
            {
                albedo         = std::pow((albedo + 0.055f) / 1.055f, 2.4f);
                const float F0 = 0.04f + (albedo - 0.04f) * floor.metallic;
                const float F  = F0 + (1.0f - F0) * fresnel;
                diffuse += (1.0f - F) * (1.0f - floor.metallic) * albedo / static_cast<float>(Math::pi) * light;
                specular += D * Vis * F * light;
            };
            channel(k_albedo.x, lit.diffuse.x, lit.specular.x);
            channel(k_albedo.y, lit.diffuse.y, lit.specular.y);
            channel(k_albedo.z, lit.diffuse.z, lit.specular.z);
        }
    }
    return lit;
}

} // namespace

TEST_SUITE("AreaLights")
{
    TEST_CASE("the_ltc_tables_are_the_published_ones")
    {
        CHECK(k_ltc_matrix[0] == 0x3c00);    // 1
        CHECK(k_ltc_amplitude[0] == 0x3c00); // 1
        CHECK(k_ltc_amplitude[1] == 0);
    }

    TEST_CASE("the_transform_gives_the_rectangle_its_edges")
    {
        Scene  scene;
        Entity light = add_rect(scene, {.position = {}, .width = -4.0f, .depth = 0.0f});

        SceneExtractor     extractor;
        const RenderScene& rs = extractor.extract(scene, IgnisTests::look_from({0.0f, 0.0f, -5.0f}));
        REQUIRE(rs.lights.size() == 1);
        const GPULightData& gpu = rs.lights[0];
        CHECK(gpu.type == LightType::Rect);
        CHECK(gpu.shadow_index == -1);
        CHECK(gpu.direction.x == doctest::Approx(2.0f));
        CHECK(gpu.edge_z == doctest::Approx(0.025f));
    }

    TEST_CASE("a_rectangle_light_matches_a_brute_force_integral")
    {
        struct Case
        {
            String      name;
            Rect        rect;
            Math::Vec3f point;
            Math::Vec3f eye;
            // The fit is close where the rectangle is reflected and rough in the faint tails beside it.
            float specular_tolerance;
        };
        const Rect overhead{.position = {0.0f, 2.0f, 0.0f}};
        // Upright, its lower half below the floor.
        const Rect upright{.position = {-2.0f, 0.3f, 0.0f}, .aim = {1.0f, 0.0f, 0.0f}, .width = 2.0f, .depth = 2.0f};
        const Case cases[] = {
            {"below", overhead, {0.0f, 0.0f, 0.0f}, {0.0f, 3.0f, -5.0f}, 45.0f},
            {"aside", overhead, {2.5f, 0.0f, 0.5f}, {4.0f, 3.0f, -5.0f}, 45.0f},
            {"grazing", overhead, {0.0f, 0.0f, -2.0f}, {0.0f, 1.0f, -8.0f}, 45.0f},
            {"down the normal", overhead, {0.5f, 0.0f, 0.0f}, {0.5f, 4.0f, -0.0001f}, 15.0f},
            {"mirrored", overhead, {0.0f, 0.0f, -1.0f}, {0.0f, 4.0f, -3.0f}, 8.0f},
            {"mirrored low", overhead, {0.0f, 0.0f, -4.0f}, {0.0f, 2.0f, -8.0f}, 8.0f},
            {"across the horizon", upright, {0.0f, 0.0f, 0.0f}, {3.0f, 3.0f, -3.0f}, 45.0f},
        };
        for (const Case& test : cases)
        {
            for (const Floor floor :
                 {Floor{0.3f, 0.0f}, Floor{0.6f, 0.0f}, Floor{1.0f, 0.0f}, Floor{0.3f, 1.0f}, Floor{0.6f, 1.0f}})
            {
                CAPTURE(test.name);
                CAPTURE(floor.roughness);
                CAPTURE(floor.metallic);
                Scene scene;
                add_floor(scene, floor);
                add_rect(scene, test.rect);

                const Lit         expected = integrate(test.rect, floor, test.point, test.eye);
                const Math::Vec3f diffuse  = shaded(scene, test.point, test.eye, k_diffuse_view);
                const Math::Vec3f specular = shaded(scene, test.point, test.eye, k_specular_view);
                CHECK(Math::abs(diffuse.x - display(expected.diffuse.x)) <= 3.0f);
                CHECK(Math::abs(diffuse.z - display(expected.diffuse.z)) <= 3.0f);
                MESSAGE(test.name, " r ", floor.roughness, " m ", floor.metallic, " diffuse ", diffuse.x, "/",
                        display(expected.diffuse.x), " specular ", specular.x, "/", display(expected.specular.x));
                INFO("specular " << specular.x << " expected " << display(expected.specular.x));
                CHECK(Math::abs(specular.x - display(expected.specular.x)) <= test.specular_tolerance);
            }
        }
    }

    TEST_CASE("the_back_of_a_rectangle_light_is_dark")
    {
        Scene scene;
        add_floor(scene, {});
        add_rect(scene, {.position = {0.0f, 2.0f, 0.0f}, .aim = {0.0f, 1.0f, 0.0f}});
        const Math::Vec3f pixel = shaded(scene, {}, {0.0f, 3.0f, -5.0f}, 0);
        CHECK(pixel.x + pixel.y + pixel.z == 0.0f);
    }

    TEST_CASE("one_intensity_means_the_same_on_every_light")
    {
        const Math::Vec3f eye{0.0f, 3.0f, -5.0f};
        const auto        lit_by = [&](const auto& add_light)
        {
            Scene scene;
            add_floor(scene, {});
            add_light(scene);
            return shaded(scene, {}, eye, 0);
        };
        const auto place = [](Scene& scene)
        {
            Entity light                                       = scene.create_entity("light");
            light.add_component<TransformComponent>().position = {0.0f, 4.0f, 0.0f};
            return light;
        };
        for (const float intensity : {16.0f, 32.0f})
        {
            CAPTURE(intensity);
            const Math::Vec3f point = lit_by(
                [&](Scene& scene)
                {
                    auto& light        = place(scene).template add_component<PointLightComponent>();
                    light.intensity    = Photometry::legacy_point_lumens(intensity);
                    light.radius       = 100.0f;
                    light.cast_shadows = false;
                });
            const Math::Vec3f spot = lit_by(
                [&](Scene& scene)
                {
                    auto& light        = place(scene).template add_component<SpotLightComponent>();
                    light.intensity    = Photometry::legacy_spot_lumens(intensity);
                    light.radius       = 100.0f;
                    light.cast_shadows = false;
                });
            const Math::Vec3f rect = lit_by(
                [&](Scene& scene)
                {
                    add_rect(scene,
                             {.position = {0.0f, 4.0f, 0.0f}, .width = 0.05f, .depth = 0.05f, .intensity = intensity});
                });
            const Math::Vec3f sun = lit_by(
                [&](Scene& scene)
                {
                    auto& light        = place(scene).template add_component<DirectionalLightComponent>();
                    light.intensity    = Photometry::legacy_lux(intensity / 16.0f);
                    light.cast_shadows = false;
                });
            CHECK(point.x > 50.0f);
            for (const Math::Vec3f& other : {spot, rect, sun})
            {
                CHECK(Math::abs(other.x - point.x) <= 2.0f);
                CHECK(Math::abs(other.z - point.z) <= 2.0f);
            }
        }
    }
}
