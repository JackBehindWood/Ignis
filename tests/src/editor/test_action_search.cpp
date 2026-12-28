#include <doctest/doctest.h>

#include <Ignis.h>

#include "Commands/ActionSearch.h"

using namespace Ignis;

TEST_CASE("action search matches label or name, ignoring case, with disabled ones last")
{
    ActionRegistry actions;
    const auto     add = [&](const char* name, const char* label, bool enabled)
    { actions.add(&actions, {.name = name, .label = label, .run = [] {}, .enabled = [enabled] { return enabled; }}); };
    add("Scene.Save", "Save Scene", false);
    add("Project.Save", "Save Project", true);
    add("Edit.Undo", "Undo", true);

    const Vector<const Action*> found = search_actions(actions, "sAvE");
    REQUIRE(found.size() == 2);
    CHECK(String(found[0]->name) == "Project.Save");
    CHECK(String(found[1]->name) == "Scene.Save");
    CHECK(search_actions(actions, "edit.").size() == 1);
    CHECK(search_actions(actions, "").size() == 3);
    CHECK(search_actions(actions, "nothing").empty());
}
