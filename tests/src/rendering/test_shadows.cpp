#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"

using namespace Ignis;

namespace
{

constexpr uint32_t k_size = 128;

struct Probe
{
    float below_caster;
    float open_floor;
};

// A floor with a small box above the origin, seen from the front; light comes from above.
template <typename AddLight>
Probe shade(AddLight add_light, bool casts)
{
    Scene scene;
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, -0.1f, 0.0f}, {10.0f, 0.2f, 10.0f});
    IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 1.0f, 0.0f}, {0.8f, 0.2f, 0.8f});
    add_light(scene, casts);

    const CameraData camera = IgnisTests::look_from({0.0f, 4.0f, -6.0f});
    const auto       image  = IgnisTests::render(scene, camera, k_size);
    const auto       at     = [&](Math::Vec3f world)
    {
        const Math::Vec4f clip = camera.view_projection * Math::Vec4f(world, 1.0f);
        return image.at(clip.x / clip.w, clip.y / clip.w).x;
    };
    return {at({0.0f, 0.0f, 0.0f}), at({1.6f, 0.0f, 0.0f})};
}

template <typename AddLight>
void check_shadow(AddLight add_light)
{
    const Probe lit    = shade(add_light, false);
    const Probe shadow = shade(add_light, true);
    CHECK(lit.below_caster > 40.0f);
    CHECK(shadow.below_caster == 0.0f);
    CHECK(shadow.open_floor == doctest::Approx(lit.open_floor).epsilon(0.02)); // no acne
}

} // namespace

TEST_SUITE("Shadows")
{
    TEST_CASE("a_directional_light_is_blocked")
    {
        check_shadow(
            [](Scene& scene, bool casts)
            {
                auto& light        = scene.create_entity("sun").add_component<DirectionalLightComponent>();
                light.direction    = {0.0f, -1.0f, 0.0f};
                light.intensity    = 2.0f;
                light.cast_shadows = casts;
            });
    }

    TEST_CASE("a_spot_light_is_blocked")
    {
        check_shadow(
            [](Scene& scene, bool casts)
            {
                Entity entity                                       = scene.create_entity("spot");
                entity.add_component<TransformComponent>().position = {0.0f, 3.0f, 0.0f};
                auto& light                                         = entity.add_component<SpotLightComponent>();
                light.direction                                     = {0.0f, -1.0f, 0.0f};
                light.inner_cone_angle                              = 40.0f;
                light.outer_cone_angle                              = 50.0f;
                light.intensity                                     = 20.0f;
                light.radius                                        = 20.0f;
                light.cast_shadows                                  = casts;
            });
    }

    TEST_CASE("a_point_light_is_blocked")
    {
        check_shadow(
            [](Scene& scene, bool casts)
            {
                Entity entity                                       = scene.create_entity("point");
                entity.add_component<TransformComponent>().position = {0.0f, 3.0f, 0.0f};
                auto& light                                         = entity.add_component<PointLightComponent>();
                light.intensity                                     = 20.0f;
                light.radius                                        = 20.0f;
                light.cast_shadows                                  = casts;
            });
    }
}
