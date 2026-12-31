#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Scene/VolumeBaker.h"
#include <Ignis/Scene/ProbeBakeFile.h>

using namespace Ignis;

TEST_SUITE("ProbeVolumes")
{
    TEST_CASE("a_glowing_box_lights_a_wall_the_screen_cannot_see_it_from")
    {
        IgnisTests::init_renderer();
        Scene scene;
        // A wall seen head on, and an emitter behind the camera.
        Entity wall = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 0.0f, -2.0f}, {4.0f, 4.0f, 0.2f});
        wall.get_component<MaterialComponent>().albedo_colour = {0.8f, 0.8f, 0.8f, 1.0f};
        Entity lamp = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 0.0f, 3.0f}, {2.0f, 2.0f, 0.5f});
        lamp.get_component<MaterialComponent>().emissive_colour    = {1.0f, 0.2f, 0.1f, 1.0f};
        lamp.get_component<MaterialComponent>().emissive_intensity = 20000.0f;
        Entity volume                                              = scene.create_entity("volume");
        volume.add_component<IrradianceVolumeComponent>();
        volume.get_component<TransformComponent>().scale = {5.0f, 5.0f, 5.0f};
        const CameraData camera = IgnisTests::look_from({0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -2.0f});

        const float dark = IgnisTests::render(scene, camera).at(0.0f, 0.0f).x;
        VolumeBaker baker;
        baker.bake(scene);
        REQUIRE(scene.probe_volumes());
        CHECK(scene.probe_volumes()->probes == 125);
        const Math::Vec3f lit = IgnisTests::render(scene, camera).at(0.0f, 0.0f);
        CHECK(lit.x > dark + 30.0f);
        CHECK(lit.x > lit.z);

        // Saved and read back, it lights the same.
        const Path file = Filesystem::temp_directory_path() / "ignis_volume_bake.igscene";
        save_probe_bake(scene, file);
        scene.set_probe_volumes(nullptr);
        load_probe_bake(scene, file);
        CHECK(IgnisTests::render(scene, camera).at(0.0f, 0.0f).x == doctest::Approx(lit.x).epsilon(0.02));
        Filesystem::remove(volume_bake_path(file));
    }

    TEST_CASE("a_probe_inside_a_box_is_moved_out_of_it")
    {
        IgnisTests::init_renderer();
        Scene scene;
        // Around the probe at (1, 1, 1), a little off its centre.
        IgnisTests::add_shape(scene, PrimitiveShape::Cube, {1.1f, 1.0f, 1.0f}, {0.6f, 0.6f, 0.6f});
        Entity volume                                             = scene.create_entity("volume");
        volume.add_component<IrradianceVolumeComponent>().spacing = 2.0f;
        volume.get_component<TransformComponent>().scale          = {4.0f, 4.0f, 4.0f};
        VolumeBaker baker;
        baker.bake(scene);
        REQUIRE(scene.probe_volumes());
        REQUIRE(scene.probe_volumes()->probes == 8);
        Vector<Math::Vec4f> data(8 * k_volume_probe_stride);
        RenderSystem::get_gri()->read_buffer(scene.probe_volumes()->data.get(), data.data(),
                                             static_cast<uint32_t>(data.size() * sizeof(Math::Vec4f)));
        const Math::Vec4f boxed = data[7 * k_volume_probe_stride];
        CHECK(boxed.x == 1.0f);
        CHECK(Math::length(Math::Vec3f{boxed.y, boxed.z, boxed.w}) > 0.2f);
        CHECK(Math::length(Math::Vec3f{data[0].y, data[0].z, data[0].w}) == 0.0f);
    }

    TEST_CASE("fog_glows_with_the_light_the_volume_holds")
    {
        IgnisTests::init_renderer();
        Scene scene;
        // A black wall shows only what the fog before it sends.
        Entity wall = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 0.0f, -2.0f}, {4.0f, 4.0f, 0.2f});
        wall.get_component<MaterialComponent>().albedo_colour = {0.0f, 0.0f, 0.0f, 1.0f};
        Entity lamp = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 0.0f, 3.0f}, {2.0f, 2.0f, 0.5f});
        lamp.get_component<MaterialComponent>().emissive_colour    = {1.0f, 0.2f, 0.1f, 1.0f};
        lamp.get_component<MaterialComponent>().emissive_intensity = 20000.0f;
        Entity haze                                                = scene.create_entity("fog");
        haze.add_component<TransformComponent>();
        haze.add_component<FogComponent>().density = 0.2f;
        Entity volume                              = scene.create_entity("volume");
        volume.add_component<IrradianceVolumeComponent>();
        volume.get_component<TransformComponent>().scale = {5.0f, 5.0f, 5.0f};
        const CameraData camera = IgnisTests::look_from({0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -2.0f});

        const float before = IgnisTests::render(scene, camera).at(0.0f, 0.0f).x;
        VolumeBaker baker;
        baker.bake(scene);
        CHECK(IgnisTests::render(scene, camera).at(0.0f, 0.0f).x > before + 10.0f);
    }

    TEST_CASE("a_live_volume_follows_the_light_going_out")
    {
        IgnisTests::init_renderer();
        Scene  scene;
        Entity wall = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 0.0f, -2.0f}, {4.0f, 4.0f, 0.2f});
        wall.get_component<MaterialComponent>().albedo_colour = {0.8f, 0.8f, 0.8f, 1.0f};
        Entity lamp = IgnisTests::add_shape(scene, PrimitiveShape::Cube, {0.0f, 0.0f, 3.0f}, {2.0f, 2.0f, 0.5f});
        lamp.get_component<MaterialComponent>().emissive_colour    = {1.0f, 0.2f, 0.1f, 1.0f};
        lamp.get_component<MaterialComponent>().emissive_intensity = 20000.0f;
        Entity volume                                              = scene.create_entity("volume");
        volume.add_component<IrradianceVolumeComponent>().live     = true;
        volume.get_component<TransformComponent>().scale           = {5.0f, 5.0f, 5.0f};
        const CameraData camera = IgnisTests::look_from({0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, -2.0f});

        VolumeBaker baker;
        baker.bake(scene);
        const float lit   = IgnisTests::render(scene, camera).at(0.0f, 0.0f).x;
        float       still = lit;
        for (int i = 0; i < 10; ++i)
        {
            still = IgnisTests::render(scene, camera).at(0.0f, 0.0f).x;
        }
        CHECK(still == doctest::Approx(lit).epsilon(0.1));
        lamp.get_component<MaterialComponent>().emissive_intensity = 0.0f;
        float after                                                = lit;
        for (int i = 0; i < 40; ++i)
        {
            after = IgnisTests::render(scene, camera).at(0.0f, 0.0f).x;
        }
        CHECK(after < lit * 0.5f);
        // Those far from the wall and the lamp sleep.
        const ProbeVolumes& baked = *scene.probe_volumes();
        Vector<Math::Vec4f> data(baked.probes * k_volume_probe_stride);
        RenderSystem::get_gri()->read_buffer(baked.data.get(), data.data(),
                                             static_cast<uint32_t>(data.size() * sizeof(Math::Vec4f)));
        uint32_t asleep = 0;
        for (uint32_t probe = 0; probe < baked.probes; ++probe)
        {
            asleep += data[probe * k_volume_probe_stride].x == 2.0f ? 1u : 0u;
        }
        CHECK(asleep > 0);
        CHECK(asleep < baked.probes);
    }
}
