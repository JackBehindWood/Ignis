#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Scene/Scene.h"
#include "Ignis/Scene/Entity.h"
#include "Ignis/Scene/ReflectedScene.h"
#include "Ignis/Scene/SceneRegistry.h"
#include "Ignis/Scene/SceneSerializer.h"
#include "Ignis/Scene/Components/Components.h"

using namespace Ignis;

namespace
{

struct Renamed
{
    float health = 100.0f;
};

String resave(const String& yaml, const char* folder, Scene& scene)
{
    const Path dir = IgnisTests::make_temp_dir(folder);
    BinaryWriter(dir / "in.igscene").write_bytes(yaml.data(), yaml.size());
    REQUIRE(SceneSerializer{}.deserialize(scene, dir / "in.igscene"));
    SceneSerializer{}.serialize(scene, dir / "out.igscene");
    BinaryReader reader(dir / "out.igscene");
    return reader.read_all_text();
}

String entity(const String& components)
{
    return "scene:\n  entities:\n    - components:\n" + components;
}

} // namespace

TEST_SUITE("SceneReflection")
{
    TEST_CASE("what_no_type_claims_is_saved_again")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        Scene        scene;
        const String out = resave(entity("        NameComponent:\n          name: a\n          mood: calm\n"
                                         "        FutureComponent:\n          power: [1, 2]\n"),
                                  "reflect_unknown", scene);
        CHECK(out.find("mood: calm") != String::npos);
        CHECK(out.find("FutureComponent:") != String::npos);
        CHECK(out.find("power: [1, 2]") != String::npos);
    }

    TEST_CASE("a_bad_value_keeps_the_default")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        Scene scene;
        resave(entity("        PointLightComponent:\n          intensity: bright\n          radius: 4\n"
                      "          color: [1, x, 0]\n"),
               "reflect_bad_value", scene);
        const auto view = scene.registry().view<PointLightComponent>();
        REQUIRE_FALSE(view.empty());
        const auto& light = view.get<PointLightComponent>(view.front());
        CHECK(light.intensity == 1.0f);
        CHECK(light.radius == 4.0f);
        CHECK(light.color.x == 1.0f);
        CHECK(light.color.y == 1.0f);
    }

    TEST_CASE("a_missing_script_class_keeps_its_properties")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        Scene        scene;
        const String out = resave(entity("        ScriptComponent:\n          script_class: Gone\n"
                                         "          properties:\n            speed: 4.5\n"),
                                  "reflect_missing_script", scene);
        CHECK(out.find("script_class: Gone") != String::npos);
        CHECK(out.find("speed: 4.5") != String::npos);
    }

    TEST_CASE("renamed_types_and_fields_load_and_a_removed_module_is_forgotten")
    {
        using namespace Reflect;
        IgnisTests::init_log();
        register_all_scene_components();
        static const Property k_properties[] = {
            make_property<&Renamed::health>("health", PropertyFlags::Save, {.renamed_from = "hp"}),
        };
        static const TypeInfo k_type = make_component<Renamed>("Vitals", k_properties, "Life");
        TypeRegistry::add(k_type, ModuleId::Project);

        Scene        scene;
        const String out = resave(entity("        Life:\n          hp: 7\n"), "reflect_renamed", scene);
        CHECK(out.find("Vitals:") != String::npos);
        CHECK(out.find("health: 7") != String::npos);
        CHECK(out.find("hp:") == String::npos);

        TypeRegistry::remove_module(ModuleId::Project);
        CHECK(TypeRegistry::find("Vitals", TypeKind::Component) == nullptr);
        CHECK(TypeRegistry::find("NameComponent", TypeKind::Component) != nullptr);
    }
}
