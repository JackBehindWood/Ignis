#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Scene/Scene.h"
#include "Ignis/Scene/Entity.h"
#include "Ignis/Scene/SceneRegistry.h"
#include "Ignis/Scene/SceneSerializer.h"
#include "Ignis/Scene/Components/Components.h"

using namespace Ignis;

namespace
{

String read_file(const Path& path)
{
    BinaryReader r(path);
    return r.read_all_text();
}

} // namespace

TEST_SUITE("SceneRoundTrip")
{
    TEST_CASE("entity_order_and_material_factors_survive_save_and_load")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        const Path dir = IgnisTests::make_temp_dir("scene_roundtrip");

        Scene scene;
        for (const char* name : {"first", "second", "third"})
        {
            MaterialComponent& material = scene.create_entity(name).add_component<MaterialComponent>();
            material.roughness_factor   = 0.25f;
            material.metallic_factor    = 0.75f;
        }

        SceneSerializer serializer;
        serializer.serialize(scene, dir / "first.scene");
        const String first = read_file(dir / "first.scene");
        CHECK(first.find("first") < first.find("second"));
        CHECK(first.find("second") < first.find("third"));

        Scene loaded;
        REQUIRE(serializer.deserialize(loaded, dir / "first.scene"));
        serializer.serialize(loaded, dir / "second.scene");
        CHECK(read_file(dir / "second.scene") == first);
    }

    TEST_CASE("a_scene_keeps_its_sky")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        const Path dir = IgnisTests::make_temp_dir("scene_sky");

        Scene scene;
        scene.create_entity("Sky").add_component<SkyComponent>().environment = "environments/dusk.hdr";
        SceneSerializer serializer;
        serializer.serialize(scene, dir / "sky.scene");

        Scene loaded;
        REQUIRE(serializer.deserialize(loaded, dir / "sky.scene"));
        const auto view = loaded.registry().view<SkyComponent>();
        REQUIRE_FALSE(view.empty());
        CHECK(view.get<SkyComponent>(view.front()).environment == "environments/dusk.hdr");
    }
}
