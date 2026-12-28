#include <doctest/doctest.h>

#include <Ignis.h>
#include <fstream>

#include "Commands/ShortcutRouter.h"
#include "../support/gpu.h"

using namespace Ignis;

namespace
{
constexpr KeyChord k_save{Key::S, Modifier::Super};
constexpr KeyChord k_other{Key::K, Modifier::Super | Modifier::Shift};

Path temp_keymap(const char* name)
{
    const Path file = Filesystem::temp_directory_path() / name;
    Filesystem::remove(file);
    return file;
}

Action named(const char* name, KeyChord chord, ActionScope scope = ActionScope::Global)
{
    return {.name = name, .label = name, .scope = scope, .default_chord = chord, .run = [] {}};
}
} // namespace

TEST_CASE("an override wins over the default until it is reset")
{
    ActionRegistry actions;
    ShortcutRouter router(actions);
    int            runs = 0;
    actions.add(&runs, {.name = "A", .label = "A", .default_chord = k_save, .run = [&] { ++runs; }});
    const Action& action = *actions.find(action_id("A"));

    actions.keymap().bind("A", k_other);
    CHECK(actions.chord(action) == k_other);
    router.key_pressed(k_save, false);
    router.key_pressed(k_other, false);
    router.dispatch();
    CHECK(runs == 1);

    actions.keymap().bind("A", {});
    CHECK_FALSE(actions.chord(action));
    actions.keymap().reset("A");
    CHECK(actions.chord(action) == k_save);
}

TEST_CASE("actions conflict in the same scope or with a global one")
{
    ActionRegistry actions;
    actions.add(&actions, named("Global", k_save));
    actions.add(&actions, named("Tree", k_save, ActionScope::SceneTree));
    actions.add(&actions, named("Assets", k_save, ActionScope::AssetBrowser));

    CHECK(actions.conflicts(*actions.find(action_id("Tree")), k_save).size() == 1);
    CHECK(actions.conflicts(*actions.find(action_id("Global")), k_save).size() == 2);
    CHECK(actions.conflicts(*actions.find(action_id("Global")), {}).empty());
}

TEST_CASE("keymap.yaml round trips, with unbound and unknown names")
{
    const Path file = temp_keymap("ignis_test_keymap.yaml");
    Keymap     saved;
    saved.bind("Scene.Save", k_other);
    saved.bind("Edit.Redo", {});
    saved.bind("Plugin.Unknown", k_save);
    REQUIRE(saved.save(file));

    Keymap loaded;
    REQUIRE(loaded.load(file));
    CHECK(loaded.chord(named("Scene.Save", k_save)) == k_other);
    CHECK_FALSE(loaded.chord(named("Edit.Redo", k_save)));
    CHECK(loaded.chord(named("Plugin.Unknown", {})) == k_save);
    Filesystem::remove(file);
}

TEST_CASE("a missing or broken keymap leaves the defaults")
{
    const Path file = temp_keymap("ignis_test_broken_keymap.yaml");
    Keymap     keymap;
    IgnisTests::init_log();
    CHECK(keymap.load(file));

    std::ofstream(file) << "bindings: [unclosed";
    CHECK_FALSE(keymap.load(file));
    CHECK(keymap.chord(named("Scene.Save", k_save)) == k_save);

    std::ofstream(file) << "version: 1\nbindings:\n  Scene.Save: \"Nonsense+Q\"\n";
    CHECK(keymap.load(file));
    CHECK(keymap.chord(named("Scene.Save", k_save)) == k_save);
    Filesystem::remove(file);
}
