#include <doctest/doctest.h>

#include <Ignis.h>
#include <Ignis/Reflection/Engine.gen.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/SceneRegistry.h>

#include "Editing/ComponentClipboard.h"
#include "Editing/ComponentDefaults.h"
#include "../support/gpu.h"

using namespace Ignis;

TEST_CASE("component actions: reset, paste and remove each undo")
{
    Reflect::register_all_scene_components();
    const auto& type = Reflect::TypeOf<TransformComponent>::get();

    Scene             scene;
    CommandDispatcher dispatcher;
    Entity            a                              = scene.create_entity("A");
    Entity            b                              = scene.create_entity("B");
    a.add_component<TransformComponent>().position.x = 3.0f;
    b.add_component<TransformComponent>();
    const auto x = [](Entity entity) { return entity.get_component<TransformComponent>().position.x; };

    reset_component(scene, a, type, AssetID{0}, dispatcher);
    CHECK(x(a) == 0.0f);
    dispatcher.undo();
    CHECK(x(a) == 3.0f);

    ComponentClipboard clipboard;
    CHECK_FALSE(clipboard.can_paste(type));
    clipboard.copy(a, type);
    CHECK(clipboard.can_paste(type));
    CHECK_FALSE(clipboard.can_paste(Reflect::TypeOf<PointLightComponent>::get()));
    clipboard.paste(scene, b, type, dispatcher);
    CHECK(x(b) == 3.0f);
    dispatcher.undo();
    CHECK(x(b) == 0.0f);

    remove_component(scene, a, type, dispatcher);
    CHECK_FALSE(a.has_component<TransformComponent>());
    dispatcher.undo();
    CHECK(x(a) == 3.0f);
}

TEST_CASE("component defaults: a changed property is found and restored")
{
    Reflect::register_all_scene_components();
    const auto&         type     = Reflect::TypeOf<PointLightComponent>::get();
    const String        defaults = default_values(type);
    PointLightComponent light;

    CHECK(changed_properties(type, &light, defaults).empty());
    light.radius += 1.0f;
    light.intensity += 1.0f;
    CHECK(changed_properties(type, &light, defaults) == Vector<String>{"intensity", "radius"});

    reset_property(type, "radius", &light, defaults);
    CHECK(changed_properties(type, &light, defaults) == Vector<String>{"intensity"});
}

TEST_CASE("component defaults: a new mesh renderer holds the fallback mesh")
{
    Reflect::register_all_scene_components();
    const auto&           type = Reflect::TypeOf<MeshRendererComponent>::get();
    MeshRendererComponent renderer;
    renderer.mesh_id = AssetID{7};

    CHECK(changed_properties(type, &renderer, default_values(type, AssetID{7})).empty());
    CHECK_FALSE(changed_properties(type, &renderer, default_values(type)).empty());
}

TEST_CASE("property filter: a component name shows everything, else matching properties")
{
    const PropertyFilter none{""};
    CHECK(none.shows_component("Point Light"));
    CHECK(none.shows_property("Point Light", "Radius", ""));

    const PropertyFilter title{"light"};
    CHECK(title.shows_property("Point Light", "Radius", ""));

    const PropertyFilter field{"rad"};
    CHECK_FALSE(field.shows_component("Point Light"));
    CHECK(field.shows_property("Point Light", "Radius", ""));
    CHECK(field.shows_property("Point Light", "Size", "Radiance"));
    CHECK_FALSE(field.shows_property("Point Light", "Intensity", ""));
}

TEST_CASE("property filter: a component is shown when any of its properties matches")
{
    Reflect::register_all_scene_components();
    const auto& type = Reflect::TypeOf<PointLightComponent>::get();

    CHECK(PropertyFilter{"point"}.shows_any("Point Light", type));
    CHECK(PropertyFilter{"radius"}.shows_any("Point Light", type));
    CHECK_FALSE(PropertyFilter{"zzz"}.shows_any("Point Light", type));
}
