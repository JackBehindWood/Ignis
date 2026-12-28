#include <doctest/doctest.h>

#include <Ignis.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/SceneRegistry.h>
#include <Ignis/Scene/SceneSerializer.h>

#include "Commands/LoadSceneCmd.h"
#include "../support/gpu.h"

using namespace Ignis;

namespace
{
Vector<String> names(Scene& scene)
{
    Vector<String> found;
    for (auto [entity, name] : scene.registry().view<NameComponent>().each())
    {
        found.push_back(name.name);
    }
    return found;
}
} // namespace

TEST_CASE("loading a scene replaces the entities, and a bad file keeps them")
{
    IgnisTests::init_log();
    Reflect::register_all_scene_components();
    const Path file = IgnisTests::make_temp_dir("load_scene") / "next.igscene";
    {
        Scene saved;
        saved.create_entity("Loaded");
        SceneSerializer{}.serialize(saved, file);
    }

    Scene             scene;
    CommandDispatcher dispatcher;
    scene.create_entity("Old");

    dispatcher.enqueue(create_unique<LoadSceneCmd>(&scene, file.parent_path() / "missing.igscene", &dispatcher));
    dispatcher.flush();
    CHECK(names(scene) == Vector<String>{"Old"});

    dispatcher.enqueue(create_unique<LoadSceneCmd>(&scene, file, &dispatcher));
    dispatcher.flush();
    CHECK(names(scene) == Vector<String>{"Loaded"});
}
