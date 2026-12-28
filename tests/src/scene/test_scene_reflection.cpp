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

struct Counter : ScriptableEntity
{
    float speed = 1.0f;
    float total = 0.0f;

    void update(float ts) override
    {
        total += speed * ts;
    }
};

void register_counter()
{
    using namespace Reflect;
    static const Property k_properties[] = {
        make_property<&Counter::speed>("speed", PropertyFlags::Save, {}),
    };
    static const TypeInfo k_type = make_script<Counter>("Counter", k_properties);
    TypeRegistry::add(k_type);
}

const Reflect::TypeInfo& component_type(const char* name)
{
    const Reflect::TypeInfo* type = Reflect::TypeRegistry::find(name, Reflect::TypeKind::Component);
    REQUIRE(type);
    return *type;
}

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
    return "scene:\n  version: 2\n  entities:\n    - components:\n" + components;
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
        CHECK(light.intensity == Photometry::legacy_point_lumens(1.0f));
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
        static const TypeInfo k_type = make_component<Renamed>("Vitals", k_properties, {.renamed_from = "Life"});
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

    TEST_CASE("a_deleted_entity_comes_back_whole")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        Scene  scene;
        Entity e                                           = scene.create_entity("Lamp");
        e.add_component<PointLightComponent>().radius      = 25.0f;
        e.add_component<MeshRendererComponent>().materials = {AssetID(5), AssetID(6)};
        const UUID         id                              = e.get_component<IDComponent>().id;
        const entt::entity handle                          = e;
        const String       snapshot                        = SceneSerializer::save_entity(e);

        scene.destroy_entity(e);
        Entity restored = scene.create_entity_raw(handle);
        SceneSerializer::load_entity(restored, snapshot);

        CHECK(static_cast<entt::entity>(restored) == handle);
        CHECK(restored.get_component<IDComponent>().id == id);
        CHECK(restored.get_component<NameComponent>().name == "Lamp");
        CHECK(restored.get_component<PointLightComponent>().radius == 25.0f);
        CHECK(restored.get_component<MeshRendererComponent>().materials == Vector<AssetID>{AssetID(5), AssetID(6)});
    }

    TEST_CASE("a_component_snapshot_restores_values_and_the_component")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        Scene  scene;
        Entity e      = scene.create_entity("Camera");
        auto&  camera = e.add_component<CameraComponent>();
        camera.camera.set_perspective(30.0f, 0.5f, 50.0f);
        camera.camera.set_aspect(2.5f);
        const Reflect::TypeInfo& type   = component_type("CameraComponent");
        const String             before = SceneSerializer::save_component(e, type);

        camera.camera.set_perspective(90.0f, 0.5f, 50.0f);
        SceneSerializer::load_component(e, type, before);
        CHECK(e.get_component<CameraComponent>().camera.fov() == 30.0f);
        CHECK(e.get_component<CameraComponent>().camera.aspect() == 2.5f);

        e.remove_component<CameraComponent>();
        SceneSerializer::load_component(e, type, before);
        CHECK(e.get_component<CameraComponent>().camera.fov() == 30.0f);
    }

    TEST_CASE("play_runs_scripts_in_a_clone_and_leaves_the_edit_scene_alone")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        register_counter();

        Scene  edit;
        Entity e                = edit.create_entity("Counting");
        auto&  script           = e.add_component<ScriptComponent>();
        script.script_class     = "Counter";
        script.saved_properties = "speed: 3";
        const UUID id           = e.get_component<IDComponent>().id;

        UniquePtr<Scene> play = SceneSerializer::clone(edit);
        Entity           copy = play->find_entity(id);
        REQUIRE(copy.is_valid());
        CHECK(static_cast<uint32_t>(copy) == static_cast<uint32_t>(e));
        CHECK_FALSE(copy.get_component<ScriptComponent>().instance);

        play->start_scripts();
        play->update(2.0f);
        const auto& instance = copy.get_component<ScriptComponent>().instance;
        REQUIRE(instance);
        CHECK(static_cast<Counter&>(*instance).total == 6.0f);
        CHECK_FALSE(e.get_component<ScriptComponent>().instance);

        play->stop_scripts();
        CHECK_FALSE(copy.get_component<ScriptComponent>().instance);
    }
}
