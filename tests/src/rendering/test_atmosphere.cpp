#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"

using namespace Ignis;

namespace
{

GPULightData extracted_sun(Math::Vec3f toward, SkyType sky_type)
{
    Scene scene;
    scene.create_entity("sky").add_component<SkyComponent>().type = sky_type;
    Entity sun                                                    = scene.create_entity("sun");
    sun.add_component<DirectionalLightComponent>().intensity      = 2.0f;
    IgnisTests::aim(sun, toward * -1.0f);

    SceneExtractor extractor;
    extractor.prepare(scene);
    return extractor.extract(scene, IgnisTests::look_from({0.0f, 1.0f, -3.0f})).lights.front();
}

} // namespace

TEST_SUITE("Atmosphere")
{
    TEST_CASE("transmittance_is_the_optical_depth_of_the_air_above")
    {
        const AtmosphereParams air = make_atmosphere_params();
        // Straight up the integrals are the scale heights and the area of the ozone tent.
        const Math::Vec3f up = transmittance_to_space(air, 0.0f, 1.0f);
        CHECK(up.x == doctest::Approx(0.940f).epsilon(0.01));
        CHECK(up.y == doctest::Approx(0.868f).epsilon(0.01));
        CHECK(up.z == doctest::Approx(0.762f).epsilon(0.01));

        const Math::Vec3f level = transmittance_to_space(air, 0.0f, 0.0f);
        CHECK(level.x > 4.0f * level.z);
        CHECK(level.x < up.x);
        CHECK(transmittance_to_space(air, 0.0f, -0.01f) == Math::Vec3f::zero());
        CHECK(sun_tint(air, {1.0f, -0.05f, 0.0f}) == Math::Vec3f::zero());
    }

    TEST_CASE("the_air_colours_the_first_directional_light_only_under_an_atmosphere")
    {
        const Math::Vec3f low = Math::normalized(Math::Vec3f{1.0f, 0.03f, 0.0f});

        const GPULightData tinted = extracted_sun(low, SkyType::Atmosphere);
        CHECK(tinted.color.x > 3.0f * tinted.color.z);
        CHECK(tinted.shadow_index == 0);

        CHECK(extracted_sun(low, SkyType::HDRI).color == Math::Vec3f::one());

        const GPULightData set = extracted_sun(Math::normalized(Math::Vec3f{1.0f, -0.2f, 0.0f}), SkyType::Atmosphere);
        CHECK(set.color == Math::Vec3f::zero());
        CHECK(set.shadow_index == -1);
    }
}
