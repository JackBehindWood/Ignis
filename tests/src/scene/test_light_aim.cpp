#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Scene/Scene.h"
#include "Ignis/Scene/Entity.h"
#include "Ignis/Scene/ReflectedScene.h"
#include "Ignis/Scene/SceneRegistry.h"
#include "Ignis/Scene/SceneSerializer.h"
#include "Ignis/Scene/Components/Components.h"
#include <yaml-cpp/yaml.h>

using namespace Ignis;

namespace
{

void check_direction(const Math::Vec3f& actual, const Math::Vec3f& expected)
{
    CHECK(actual.x == doctest::Approx(expected.x).epsilon(1e-4));
    CHECK(actual.y == doctest::Approx(expected.y).epsilon(1e-4));
    CHECK(actual.z == doctest::Approx(expected.z).epsilon(1e-4));
}

void load(Scene& scene, const String& name, const String& yaml)
{
    const Path file = IgnisTests::make_temp_dir(name.c_str()) / "in.igscene";
    BinaryWriter(file).write_bytes(yaml.data(), yaml.size());
    REQUIRE(SceneSerializer{}.deserialize(scene, file));
}

Entity only_entity(Scene& scene)
{
    for (Entity entity : scene.get_entities())
    {
        return entity;
    }
    return {};
}

} // namespace

TEST_SUITE("LightAim")
{
    TEST_CASE("a_light_or_camera_added_alone_gets_a_transform")
    {
        Scene scene;
        CHECK(scene.create_entity("a").add_component<DirectionalLightComponent>().intensity ==
              Photometry::legacy_lux(1.0f));
        for (Entity entity : scene.get_entities())
        {
            REQUIRE(entity.has_component<TransformComponent>());
        }
        Entity point = scene.create_entity("point");
        point.add_component<PointLightComponent>();
        Entity spot = scene.create_entity("spot");
        spot.add_component<SpotLightComponent>();
        Entity camera = scene.create_entity("camera");
        camera.add_component<CameraComponent>();
        CHECK(point.has_component<TransformComponent>());
        CHECK(spot.has_component<TransformComponent>());
        CHECK(camera.has_component<TransformComponent>());
    }

    TEST_CASE("an_unturned_light_aims_down")
    {
        check_direction(TransformComponent{}.light_direction(), {0.0f, -1.0f, 0.0f});
    }

    TEST_CASE("light_rotation_aims_along_any_direction_without_roll")
    {
        const Math::Vec3f directions[] = {{0, -1, 0},
                                          {0, 1, 0},
                                          {1, 0, 0},
                                          {-1, 0, 0},
                                          {0, 0, 1},
                                          {0, 0, -1},
                                          {0.3f, -0.8f, 0.5f},
                                          {-0.5f, 0.5f, -0.7f},
                                          {0.0f, -0.447f, 0.894f}};
        for (const Math::Vec3f& wanted : directions)
        {
            TransformComponent transform;
            transform.rotation = Math::light_rotation(wanted);
            check_direction(transform.light_direction(), Math::normalized(wanted));
            CHECK(transform.rotation.rotate({1.0f, 0.0f, 0.0f}).y == doctest::Approx(0.0f));
        }
    }

    TEST_CASE("an_old_direction_becomes_the_rotation_and_is_not_saved_again")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        Scene scene;
        load(scene, "aim_old",
             "scene:\n  entities:\n    - components:\n        SpotLightComponent:\n"
             "          direction: [0.5, -0.5, 0]\n");
        Entity entity = only_entity(scene);
        check_direction(entity.get_component<TransformComponent>().light_direction(),
                        Math::normalized(Math::Vec3f{0.5f, -0.5f, 0.0f}));
        CHECK(SceneSerializer::save_entity(entity).find("direction") == String::npos);
    }

    TEST_CASE("a_light_listed_before_its_transform_keeps_the_saved_transform")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        Scene scene;
        load(scene, "aim_order",
             "scene:\n  entities:\n    - components:\n        PointLightComponent:\n          radius: 3\n"
             "        TransformComponent:\n          position: [1, 2, 3]\n");
        CHECK(only_entity(scene).get_component<TransformComponent>().position.y == 2.0f);
    }

    TEST_CASE("every_light_of_the_old_lab_scene_aims_where_it_did")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        const Path file = Path(IG_TEST_DATA_DIR) / "lighting_lab_old.igscene";
        Scene      scene;
        REQUIRE(SceneSerializer{}.deserialize(scene, file));

        size_t           checked = 0;
        BinaryReader     reader(file);
        const YAML::Node root = YAML::Load(reader.read_all_text().c_str());
        for (const YAML::Node& node : root["scene"]["entities"])
        {
            const YAML::Node components = node["components"];
            for (const char* type : {"DirectionalLightComponent", "SpotLightComponent"})
            {
                if (!components[type])
                {
                    continue;
                }
                const YAML::Node  d = components[type]["direction"];
                const Math::Vec3f wanted{d[0].as<float>(), d[1].as<float>(), d[2].as<float>()};
                const Entity      entity = scene.find_entity(UUID{components["IDComponent"]["id"].as<uint64_t>()});
                REQUIRE(entity.is_valid());
                check_direction(Entity{entity}.get_component<TransformComponent>().light_direction(),
                                Math::normalized(wanted));
                ++checked;
            }
        }
        CHECK(checked == 5);
    }
}
