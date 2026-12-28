#include <doctest/doctest.h>

#include <Ignis.h>
#include "../support/gpu.h"
#include "Editing/LightHandles.h"
#include <Ignis/Scene/ReflectedScene.h>
#include <Ignis/Scene/SceneRegistry.h>
#include <Ignis/Scene/Components/Components.h>

using namespace Ignis;

namespace
{

struct Fixture
{
    Scene             scene;
    CommandDispatcher dispatcher;
    Entity            entity;

    Fixture()
    {
        IgnisTests::init_log();
        Reflect::register_all_scene_components();
        entity = scene.create_entity("light");
        entity.add_component<TransformComponent>();
    }

    TransformComponent& transform()
    {
        return entity.get_component<TransformComponent>();
    }

    Optional<LightHandle> handle(LightHandleKind kind, uint8_t side = 0)
    {
        for (const LightHandle& handle : light_handles(entity, 2.0f))
        {
            if (handle.kind == kind && handle.side == side)
            {
                return handle;
            }
        }
        return NullOpt;
    }

    // Drags the handle to where a ray from `eye` through `target` takes it.
    void drag(LightHandleKind kind, Math::Vec3f eye, Math::Vec3f target, uint8_t side = 0)
    {
        const Optional<LightHandle> grabbed = handle(kind, side);
        REQUIRE(grabbed);
        LightHandleDrag drag;
        drag.begin(entity, *grabbed);
        drag.update(scene, {eye, target - eye}, 2.0f);
        drag.end(scene, dispatcher);
    }
};

} // namespace

TEST_CASE("light handles: each light has its own")
{
    Fixture f;
    CHECK(light_handles(f.entity, 2.0f).empty());
    f.entity.add_component<PointLightComponent>();
    CHECK(light_handles(f.entity, 2.0f).size() == 6);
    f.entity.remove_component<PointLightComponent>();
    f.entity.add_component<SpotLightComponent>();
    CHECK(light_handles(f.entity, 2.0f).size() == 9);
    f.entity.remove_component<SpotLightComponent>();
    f.entity.add_component<DirectionalLightComponent>();
    REQUIRE(f.handle(LightHandleKind::Direction));
    CHECK(f.handle(LightHandleKind::Direction)->position.y == doctest::Approx(-2.0f));
}

TEST_CASE("light handles: the nearest to the mouse is picked")
{
    const Vector<LightHandle> handles  = {{LightHandleKind::PointRadius, 0, {0.0f, 0.0f, 0.5f}},
                                          {LightHandleKind::PointRadius, 1, {0.2f, 0.0f, 0.5f}}};
    const Math::Mat4f         identity = Math::Mat4f::identity();
    const auto                picked   = pick_handle(handles, identity, {0, 0}, {100, 100}, {59, 50}, 8.0f);
    REQUIRE(picked);
    CHECK(picked->side == 1);
    CHECK_FALSE(pick_handle(handles, identity, {0, 0}, {100, 100}, {10, 10}, 8.0f));
}

TEST_CASE("light handles: dragging sets the point radius and undoes at once")
{
    Fixture f;
    f.entity.add_component<PointLightComponent>().radius = 2.0f;
    f.drag(LightHandleKind::PointRadius, {5.0f, 0.0f, -10.0f}, {5.0f, 0.0f, 0.0f});
    CHECK(f.entity.get_component<PointLightComponent>().radius == doctest::Approx(5.0f));
    f.dispatcher.undo();
    CHECK(f.entity.get_component<PointLightComponent>().radius == 2.0f);
    CHECK_FALSE(f.dispatcher.can_undo());
}

TEST_CASE("light handles: an axis seen end on keeps its value")
{
    Fixture f;
    f.entity.add_component<PointLightComponent>().radius = 2.0f;
    f.drag(LightHandleKind::PointRadius, {-10.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f});
    CHECK(f.entity.get_component<PointLightComponent>().radius == 2.0f);
    CHECK_FALSE(f.dispatcher.can_undo());
}

TEST_CASE("light handles: dragging sets the spot range and cone")
{
    Fixture f;
    auto&   spot = f.entity.add_component<SpotLightComponent>(); // aims down, 20 and 30 degrees
    spot.radius  = 4.0f;
    f.drag(LightHandleKind::SpotRange, {0.0f, -6.0f, -10.0f}, {0.0f, -6.0f, 0.0f});
    CHECK(spot.radius == doctest::Approx(6.0f));

    // Side 0 is the light's +X; 45 degrees off straight down.
    f.drag(LightHandleKind::SpotOuter, {3.0f, -3.0f, -10.0f}, {3.0f, -3.0f, 0.0f});
    CHECK(spot.outer_cone_angle == doctest::Approx(45.0f));

    f.drag(LightHandleKind::SpotInner, {9.0f, -1.0f, -10.0f}, {9.0f, -1.0f, 0.0f});
    CHECK(spot.inner_cone_angle == doctest::Approx(44.5f));
    f.drag(LightHandleKind::SpotOuter, {-9.0f, -1.0f, -10.0f}, {-9.0f, -1.0f, 0.0f});
    CHECK(spot.outer_cone_angle == doctest::Approx(45.0f));
}

TEST_CASE("light handles: dragging the arrow turns the sun")
{
    Fixture f;
    f.entity.add_component<DirectionalLightComponent>();
    f.drag(LightHandleKind::Direction, {2.0f, 0.0f, -10.0f}, {2.0f, 0.0f, 0.0f});
    CHECK(f.transform().light_direction().x == doctest::Approx(1.0f));
    f.dispatcher.undo();
    CHECK(f.transform().light_direction().y == doctest::Approx(-1.0f));
}

TEST_CASE("light handles: a cancelled drag leaves no trace")
{
    Fixture f;
    f.entity.add_component<PointLightComponent>().radius = 2.0f;
    LightHandleDrag drag;
    drag.begin(f.entity, *f.handle(LightHandleKind::PointRadius));
    drag.update(f.scene, {{5.0f, 0.0f, -10.0f}, {0.0f, 0.0f, 1.0f}}, 2.0f);
    drag.cancel(f.scene);
    CHECK_FALSE(drag.active());
    CHECK(f.entity.get_component<PointLightComponent>().radius == 2.0f);
    CHECK_FALSE(f.dispatcher.can_undo());
}

TEST_CASE("light handles: each says what it changes and its value")
{
    Scene  scene;
    Entity entity         = scene.create_entity();
    auto&  spot           = entity.add_component<SpotLightComponent>();
    spot.radius           = 14.0f;
    spot.inner_cone_angle = 18.0f;
    spot.outer_cone_angle = 28.0f;
    CHECK(handle_label(scene, entity, {LightHandleKind::SpotRange}) == "Range 14.0 m");
    CHECK(handle_label(scene, entity, {LightHandleKind::SpotOuter}) == "Outer angle 28 deg");
    CHECK(handle_label(scene, entity, {LightHandleKind::SpotInner}) == "Inner angle 18 deg");
    entity.add_component<PointLightComponent>().radius = 6.0f;
    CHECK(handle_label(scene, entity, {LightHandleKind::PointRadius}) == "Radius 6.0 m");

    entity.add_component<DirectionalLightComponent>();
    const LightHandle arrow{LightHandleKind::Direction};
    CHECK(handle_label(scene, entity, arrow) == "Light direction");

    // Only the light an atmosphere follows is its sun.
    auto& sky = scene.create_entity("sky").add_component<SkyComponent>();
    CHECK(handle_label(scene, entity, arrow) == "Sun direction");
    Entity other = scene.create_entity("fill");
    other.add_component<TransformComponent>();
    other.add_component<DirectionalLightComponent>().intensity = 0.1f;
    CHECK(handle_label(scene, other, arrow) == "Light direction");
    sky.type = SkyType::HDRI;
    CHECK(handle_label(scene, entity, arrow) == "Light direction");
}

TEST_CASE("light handles: an area light is resized by its edges and undone as one step")
{
    Fixture f;
    f.entity.add_component<RectLightComponent>();
    f.transform().scale = {2.0f, 1.0f, -4.0f};
    CHECK(light_handles(f.entity, 2.0f).size() == 5);
    REQUIRE(f.handle(LightHandleKind::RectSize, 2));
    CHECK(f.handle(LightHandleKind::RectSize, 2)->position.z == doctest::Approx(2.0f));

    f.drag(LightHandleKind::RectSize, {3.0f, 5.0f, 0.0f}, {3.0f, 0.0f, 0.0f});
    CHECK(f.transform().scale.x == doctest::Approx(6.0f));
    f.drag(LightHandleKind::RectSize, {0.0f, 5.0f, 1.0f}, {0.0f, 0.0f, 1.0f}, 2);
    CHECK(f.transform().scale.z == doctest::Approx(-2.0f));
    f.dispatcher.undo();
    CHECK(f.transform().scale.z == doctest::Approx(-4.0f));

    f.drag(LightHandleKind::RectRange, {5.0f, -3.0f, 0.0f}, {0.0f, -3.0f, 0.0f});
    CHECK(f.entity.get_component<RectLightComponent>().radius == doctest::Approx(3.0f));
}
