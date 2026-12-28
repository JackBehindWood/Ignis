#include <doctest/doctest.h>

#include <Ignis.h>
#include "../support/gpu.h"
#include "Commands/AlignWithView.h"
#include <Ignis/Scene/ReflectedScene.h>
#include <Ignis/Scene/SceneRegistry.h>

using namespace Ignis;

TEST_CASE("align with view: a camera looks, and a spot aims, where the viewer looked")
{
    IgnisTests::init_log();
    Reflect::register_all_scene_components();
    Scene             scene;
    CommandDispatcher dispatcher;
    const Math::Vec3f eye{3.0f, 4.0f, -5.0f};
    const Math::Vec3f forward = Math::normalized(Math::Vec3f{} - eye);
    const CameraData  view    = CameraData::from_matrices(Math::look_at(eye, Math::Vec3f{}, {0.0f, 1.0f, 0.0f}),
                                                          Math::perspective_reversed(1.0f, 1.0f, 0.1f, 100.0f), eye);

    Entity camera = scene.create_entity("camera");
    camera.add_component<CameraComponent>();
    align_with_view(scene, camera, view, dispatcher);
    const TransformComponent& placed = camera.get_component<TransformComponent>();
    CHECK(placed.position.x == 3.0f);
    CHECK(placed.rotation.rotate({0.0f, 0.0f, 1.0f}).dot(forward) == doctest::Approx(1.0f));
    CHECK(placed.rotation.rotate({1.0f, 0.0f, 0.0f}).y == doctest::Approx(0.0f));

    Entity spot = scene.create_entity("spot");
    spot.add_component<SpotLightComponent>();
    align_with_view(scene, spot, view, dispatcher);
    CHECK(spot.get_component<TransformComponent>().light_direction().dot(forward) == doctest::Approx(1.0f));

    dispatcher.undo();
    CHECK(spot.get_component<TransformComponent>().light_direction().y == doctest::Approx(-1.0f));
    CHECK(spot.get_component<TransformComponent>().position.x == 0.0f);
}
