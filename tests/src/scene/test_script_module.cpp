#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Scene/Components/Components.h"
#include "Ignis/Scene/Entity.h"
#include "Ignis/Scene/Scene.h"
#include "Ignis/Scene/SceneRegistry.h"
#include "Ignis/Scripting/ScriptModule.h"

using namespace Ignis;

namespace
{

Path built_library()
{
    return Path(IG_TEST_SCRIPTS_DIR) / DynamicLibrary::file_name("Scripts_TestProject");
}

const Reflect::TypeInfo* spinner()
{
    return Reflect::TypeRegistry::find("Spinner", Reflect::TypeKind::Script);
}

} // namespace

TEST_SUITE("ScriptModule")
{
    TEST_CASE("a_project_script_loads_runs_and_reloads")
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        ScriptModule module(built_library());

        REQUIRE_MESSAGE(module.load(), module.error());
        REQUIRE(spinner());

        Scene  scene;
        Entity e = scene.create_entity("Spinning");
        e.add_component<TransformComponent>();
        auto& script            = e.add_component<ScriptComponent>();
        script.script_class     = "Spinner";
        script.saved_properties = "speed: 90";
        scene.start_scripts();
        scene.update(1.0f);
        CHECK(e.get_component<TransformComponent>().rotation.w < 0.9f);
        scene.stop_scripts();

        const Reflect::TypeInfo* first = spinner();
        const size_t             count = Reflect::TypeRegistry::of_kind(Reflect::TypeKind::Script).size();
        REQUIRE(module.load());
        REQUIRE(spinner());
        CHECK(spinner() != first);
        CHECK(Reflect::TypeRegistry::of_kind(Reflect::TypeKind::Script).size() == count);

        module.unload();
        CHECK(spinner() == nullptr);
    }

    TEST_CASE("a_broken_build_keeps_the_loaded_module")
    {
        IgnisTests::init_log();
        const Path library = IgnisTests::make_temp_dir("script_module") / built_library().filename();
        Filesystem::copy_file(built_library(), library);
        ScriptModule module(library);
        REQUIRE_MESSAGE(module.load(), module.error());
        CHECK_FALSE(module.has_new_build());

        const Reflect::TypeInfo* loaded = spinner();
        BinaryWriter(library).write_bytes("broken", 6);
        CHECK(module.has_new_build());
        CHECK_FALSE(module.load());
        CHECK_FALSE(module.error().empty());
        CHECK_FALSE(module.has_new_build());
        CHECK(spinner() == loaded);
    }
}
