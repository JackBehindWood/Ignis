#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"

using namespace Ignis;

// Stored pixels of fixed scenes. A change in shading must update them on purpose.
namespace
{

void check_pixel(const Math::Vec3f& actual, const Math::Vec3f& expected)
{
    CAPTURE(actual.x);
    CAPTURE(actual.y);
    CAPTURE(actual.z);
    CHECK(Math::abs(actual.x - expected.x) <= 3.0f);
    CHECK(Math::abs(actual.y - expected.y) <= 3.0f);
    CHECK(Math::abs(actual.z - expected.z) <= 3.0f);
}

IgnisTests::Image lit_sphere(float roughness, float metallic, bool point)
{
    Scene  scene;
    Entity sphere             = IgnisTests::add_shape(scene, PrimitiveShape::Sphere, {}, {2.0f, 2.0f, 2.0f});
    auto&  material           = sphere.get_component<MaterialComponent>();
    material.albedo_colour    = {0.8f, 0.4f, 0.2f, 1.0f};
    material.roughness_factor = roughness;
    material.metallic_factor  = metallic;

    Entity light = scene.create_entity("light");
    if (point)
    {
        light.add_component<TransformComponent>().position = {1.0f, 1.0f, -2.0f};
        auto& lc                                           = light.add_component<PointLightComponent>();
        lc.intensity                                       = Photometry::legacy_point_lumens(8.0f);
    }
    else
    {
        auto& lc = light.add_component<DirectionalLightComponent>();
        IgnisTests::aim(light, {-0.5f, -0.5f, 0.7f});
        lc.intensity = Photometry::legacy_lux(3.0f);
    }
    return IgnisTests::render(scene, IgnisTests::look_from({0.0f, 0.0f, -4.0f}));
}

} // namespace

TEST_SUITE("Reference")
{
    TEST_CASE("a_rough_dielectric_under_a_directional_light")
    {
        const auto image = lit_sphere(0.8f, 0.0f, false);
        check_pixel(image.at(0.0f, 0.0f), {195, 100, 45});
        check_pixel(image.at(0.2f, 0.2f), {209, 121, 62});
        check_pixel(image.at(-0.3f, -0.2f), {137, 50, 18});
    }

    TEST_CASE("a_glossy_metal_under_a_directional_light")
    {
        const auto image = lit_sphere(0.35f, 1.0f, false);
        check_pixel(image.at(0.0f, 0.0f), {94, 27, 5});
        check_pixel(image.at(0.2f, 0.2f), {255, 243, 197});
    }

    TEST_CASE("a_dielectric_under_a_point_light")
    {
        const auto image = lit_sphere(0.6f, 0.0f, true);
        check_pixel(image.at(0.0f, 0.0f), {176, 80, 34});
        check_pixel(image.at(0.2f, 0.2f), {220, 158, 116});
    }
}
