#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Rendering/Resources/RenderTexture2D.h"

using namespace Ignis;

namespace
{

// A scene environment with a flat colour per face: red says which face, in steps of 40 from +X.
struct FaceSky
{
    explicit FaceSky(uint8_t step)
    {
        IgnisTests::init_renderer();
        GRITexture2DDesc desc;
        desc.width = desc.height = 4;
        desc.format              = GRIPixelFormat::RGBA8Unorm;
        desc.is_cubemap          = true;
        GRITexture2DPtr cube     = RenderSystem::get_gri()->create_cubemap(desc);
        for (uint32_t face = 0; face < 6; ++face)
        {
            Vector<uint8_t> pixels;
            for (int i = 0; i < 16; ++i)
            {
                const uint8_t texel[4] = {static_cast<uint8_t>(face * step), 0, 0, 255};
                pixels.insert(pixels.end(), texel, texel + 4);
            }
            RenderSystem::get_gri()->update_texture(cube.get(), face, 0, pixels.data(), pixels.size());
        }
        const auto sky = create_shared<RenderTexture2D>(cube, 4u, 4u, desc.format);
        Renderer::get_global_cache().set_scene_environment({sky, sky, sky});
    }
    ~FaceSky()
    {
        Renderer::get_global_cache().set_scene_environment({});
    }
};

float red_ahead(Scene& scene, Math::Vec3f forward)
{
    return IgnisTests::render(scene, IgnisTests::look_from({}, forward), 64).at(0.0f, 0.0f).x;
}

} // namespace

TEST_SUITE("Sky")
{
    TEST_CASE("the_procedural_sky_has_its_sun_where_the_light_comes_from")
    {
        const FaceSky black(0);
        Scene         scene;
        scene.create_entity("sky").add_component<SkyComponent>();
        const Math::Vec3f toward = Math::normalized(Math::Vec3f{0.0f, 1.0f, 1.0f});
        CHECK(red_ahead(scene, toward) == 0.0f);

        Entity sun = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, toward * -1.0f);
        CHECK(red_ahead(scene, toward) > 200.0f);
        CHECK(red_ahead(scene, {0.0f, 1.0f, -1.0f}) == 0.0f);

        sun.get_component<DirectionalLightComponent>().intensity = 0.0f;
        CHECK(red_ahead(scene, toward) == 0.0f);
    }

    TEST_CASE("an_hdr_sky_turns_with_the_yaw_of_its_entity")
    {
        const FaceSky faces(40);
        Scene         scene;
        Entity        sky                             = scene.create_entity("sky");
        sky.add_component<SkyComponent>().environment = "any.hdr";
        auto&             transform                   = sky.add_component<TransformComponent>();
        const Math::Vec3f ahead                       = {0.0f, 0.0f, 1.0f};
        const float       plus_z                      = red_ahead(scene, ahead);
        const float       minus_z                     = red_ahead(scene, {0.0f, 0.0f, -1.0f});
        const float       minus_x                     = red_ahead(scene, {-1.0f, 0.0f, 0.0f});

        transform.rotation = Math::Quatf::from_axis_angle({0.0f, 1.0f, 0.0f}, Math::pi);
        CHECK(red_ahead(scene, ahead) == minus_z);

        // Whichever way a quarter turn goes, it brings in a side face; the yaw of forward says which.
        transform.rotation = Math::Quatf::from_axis_angle({0.0f, 1.0f, 0.0f}, -Math::pi * 0.5f);
        REQUIRE(transform.rotation.rotate(ahead).x == doctest::Approx(1.0f));
        CHECK(red_ahead(scene, ahead) == minus_x);
        CHECK(red_ahead(scene, ahead) != plus_z);
    }
}
