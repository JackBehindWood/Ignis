#include <doctest/doctest.h>

#include <Ignis.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/SceneRegistry.h>

#include "Editing/PanelStates.h"
#include "Editing/PlaySession.h"
#include "Editing/WorkspaceRouting.h"

using namespace Ignis;

TEST_CASE("play runs a copy that stop throws away, and the selection follows")
{
    Reflect::register_all_scene_components();
    Scene  edit;
    Entity entity = edit.create_entity("box");
    entity.add_component<TransformComponent>();

    PlaySession play(edit);
    Entity      selected = entity;
    play.start(selected);
    REQUIRE(play.playing());
    CHECK(&play.scene() != &edit);
    REQUIRE(selected.is_valid());
    CHECK(selected.get_component<IDComponent>().id == entity.get_component<IDComponent>().id);
    selected.get_component<TransformComponent>().position.x = 5.0f;

    play.stop(selected);
    CHECK(&play.scene() == &edit);
    CHECK(selected == entity);
    CHECK(entity.get_component<TransformComponent>().position.x == 0.0f);
}

TEST_CASE("panel states open, close, reset and report what is seen")
{
    PanelStates   panels;
    const PanelId defaults[] = {1, 2};
    panels.reset(defaults);
    CHECK(panels.is_open(1));
    CHECK_FALSE(panels.is_open(3));
    CHECK_FALSE(panels.take_focus());

    panels.open(3);
    CHECK(panels.take_focus() == Optional<PanelId>(3));
    panels.set_visible(3, true);
    CHECK(panels.is_visible(3));
    panels.close(3);
    CHECK_FALSE(panels.is_visible(3));

    panels.close(1);
    panels.request_layout_reset();
    CHECK(panels.take_layout_reset());
    CHECK_FALSE(panels.take_layout_reset());
    panels.reset(defaults);
    CHECK(panels.is_open(1));
}

TEST_CASE("a panel is looked for in the active workspace first, then in the one that has it")
{
    const PanelId         scene[]      = {1, 2};
    const PanelId         material[]   = {2, 3};
    const WorkspacePanels workspaces[] = {{1, scene}, {2, material}};

    CHECK(workspace_showing(workspaces, 1, 2) == 1);
    CHECK(workspace_showing(workspaces, 2, 2) == 2);
    CHECK(workspace_showing(workspaces, 1, 3) == 2);
    CHECK(workspace_showing(workspaces, 2, 1) == 1);
    // One that floats is shown where you are.
    CHECK(workspace_showing(workspaces, 2, 9) == 2);

    CHECK(panel_window_name("Console", 1) == "Console");
    CHECK(panel_window_name("Console", 2) == "Console###Console@2");
}

TEST_CASE("a switch made in code is not undone by the tab bar, and a click still switches")
{
    WorkspaceTabs tabs;
    // The bar starts on its first tab while the second is wanted.
    CHECK(tabs.must_select(2, 2));
    CHECK_FALSE(tabs.selected(1, 2));
    CHECK_FALSE(tabs.selected(2, 2));
    CHECK_FALSE(tabs.must_select(2, 2));

    CHECK(tabs.selected(1, 2) == Optional<uint32_t>(1));
    CHECK(tabs.must_select(1, 1));
    CHECK_FALSE(tabs.selected(1, 1));
}
