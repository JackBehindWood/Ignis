#include <doctest/doctest.h>

#include <Ignis.h>
#include <Ignis/Scene/Components/Components.h>

#include "Commands/ShortcutRouter.h"
#include "Commands/CreateEntityCmd.h"
#include "Commands/CreateSkyCmd.h"

using namespace Ignis;

namespace
{
constexpr KeyChord k_delete{Key::Delete};
} // namespace

TEST_CASE("a disabled or unknown action does not run")
{
    ActionRegistry actions;
    int            runs    = 0;
    bool           enabled = false;
    actions.add(&runs, {.name = "A", .label = "A", .run = [&] { ++runs; }, .enabled = [&] { return enabled; }});

    CHECK_FALSE(actions.run(action_id("A")));
    CHECK_FALSE(actions.run(action_id("Missing")));
    enabled = true;
    CHECK(actions.run(action_id("A")));
    CHECK(runs == 1);

    actions.remove(&runs);
    CHECK_FALSE(actions.find(action_id("A")));
}

TEST_CASE("a chord bound twice runs only in the focused scope, and Global is last")
{
    ActionRegistry actions;
    ShortcutRouter router(actions);
    String         ran;
    const auto     add = [&](const char* name, ActionScope scope)
    {
        actions.add(&ran, {.name          = name,
                           .label         = name,
                           .scope         = scope,
                           .default_chord = k_delete,
                           .run           = [&ran, name] { ran += name; }});
    };
    add("g", ActionScope::Global);
    add("b", ActionScope::AssetBrowser);
    add("t", ActionScope::SceneTree);

    const auto press = [&](bool repeat)
    {
        router.key_pressed(k_delete, repeat);
        router.dispatch();
    };
    press(false);
    router.set_active(ActionScope::AssetBrowser, true);
    press(false);
    router.reset_scopes();
    router.set_active(ActionScope::SceneTree, true);
    press(false);
    press(true);
    CHECK(ran == "gbt");
}

TEST_CASE("creating an entity undoes and redoes with the same UUID and parts")
{
    Scene             scene;
    CommandDispatcher dispatcher;
    Entity            selected;
    dispatcher.commit(create_unique<CreateEntityCmd>(&scene, "Sky", &selected,
                                                     [](Entity entity) { entity.add_component<SkyComponent>(); }));
    REQUIRE(selected.is_valid());
    const UUID id = selected.get_component<IDComponent>().id;

    dispatcher.undo();
    CHECK_FALSE(scene.find_entity(id).is_valid());
    dispatcher.redo();
    REQUIRE(scene.find_entity(id).is_valid());
    CHECK(scene.find_entity(id).has_component<SkyComponent>());
    CHECK(scene.find_entity(id).get_component<SkyComponent>().type == SkyType::Atmosphere);
}

TEST_CASE("creating a sky brings a sun only to a scene without one")
{
    Scene             scene;
    CommandDispatcher dispatcher;
    Entity            selected;
    const auto        suns = [&] { return scene.registry().view<DirectionalLightComponent>().size(); };

    dispatcher.commit(create_unique<CreateSkyCmd>(&scene, &selected));
    REQUIRE(selected.has_component<SkyComponent>());
    REQUIRE(suns() == 1);
    const auto lights = scene.registry().view<DirectionalLightComponent>();
    CHECK(scene.registry().get<DirectionalLightComponent>(lights.front()).atmosphere_sun);

    dispatcher.undo();
    CHECK(suns() == 0);
    CHECK(scene.registry().view<SkyComponent>().empty());
    dispatcher.redo();
    CHECK(suns() == 1);

    dispatcher.commit(create_unique<CreateSkyCmd>(&scene, &selected));
    CHECK(suns() == 1);
}
