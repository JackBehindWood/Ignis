#include <doctest/doctest.h>

#include <Ignis.h>
#include <Ignis/Reflection/Engine.gen.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/SceneRegistry.h>

#include "Editing/ComponentEdits.h"
#include "Editing/ComponentList.h"
#include "../support/gpu.h"

using namespace Ignis;

TEST_CASE("components: names, listing and adding with undo")
{
    Reflect::register_all_scene_components();
    const auto& mesh = Reflect::TypeOf<MeshRendererComponent>::get();

    CHECK(prettify("cast_shadows") == "Cast Shadows");
    CHECK(component_title(mesh) == "Mesh Renderer");
    CHECK_FALSE(is_listed(Reflect::TypeOf<IDComponent>::get()));
    CHECK_FALSE(is_listed(Reflect::TypeOf<NameComponent>::get()));
    CHECK(is_listed(mesh));

    Scene             scene;
    CommandDispatcher dispatcher;
    Entity            entity = scene.create_entity("E");

    add_component(scene, entity, mesh, AssetID{7}, dispatcher);
    REQUIRE(entity.has_component<MeshRendererComponent>());
    CHECK(entity.get_component<MeshRendererComponent>().mesh_id == AssetID{7});
    dispatcher.undo();
    CHECK_FALSE(entity.has_component<MeshRendererComponent>());
}

TEST_CASE("components: a drag over many frames is one step of history")
{
    Reflect::register_all_scene_components();
    const auto& type = Reflect::TypeOf<TransformComponent>::get();

    Scene             scene;
    CommandDispatcher dispatcher;
    Entity            entity   = scene.create_entity("E");
    auto&             position = entity.add_component<TransformComponent>().position;
    ComponentEdits    edits;

    for (const float x : {1.0f, 2.0f, 3.0f})
    {
        const Optional<String> before = snapshot_component(entity, type);
        position.x                    = x;
        edits.track(entity, type, before);
    }
    edits.flush(scene, dispatcher);
    dispatcher.undo();
    CHECK(entity.get_component<TransformComponent>().position.x == 0.0f);

    edits.track(entity, type, snapshot_component(entity, type));
    edits.flush(scene, dispatcher);
    CHECK_FALSE(dispatcher.can_undo());
}
