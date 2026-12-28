#include <doctest/doctest.h>

#include <Ignis.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/SceneRegistry.h>

#include "Workspace/PanelStates.h"
#include "Workspace/PlaySession.h"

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
