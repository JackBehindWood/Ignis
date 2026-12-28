#include <doctest/doctest.h>

#include <Ignis.h>
#include "Editing/ViewCamera.h"
#include <Ignis/Scene/Components/Components.h>

using namespace Ignis;

namespace
{

Entity add_camera(Scene& scene, Math::Vec3f position)
{
    Entity entity                                       = scene.create_entity("camera");
    entity.add_component<CameraComponent>().is_primary  = true;
    entity.get_component<TransformComponent>().position = position;
    return entity;
}

const CameraData k_editor = CameraData::from_matrices(Math::Mat4f::identity(), Math::Mat4f::identity(), {9, 9, 9});

} // namespace

TEST_CASE("play camera: it has the aspect of the view")
{
    Scene scene;
    add_camera(scene, {});
    const Optional<CameraData> wide = scene.get_primary_camera_data(2.0f);
    REQUIRE(wide);
    CHECK(Math::extract_perspective_params(wide->projection).aspect == doctest::Approx(2.0f));
}

TEST_CASE("play camera: it rolls with its transform")
{
    Scene  scene;
    Entity camera = add_camera(scene, {});
    // Half a turn about the view axis puts the ground on top.
    camera.get_component<TransformComponent>().rotation = {0.0f, 0.0f, 1.0f, 0.0f};
    const Optional<CameraData> data                     = scene.get_primary_camera_data(1.0f);
    REQUIRE(data);
    CHECK(Math::extract_view_basis(data->view).up.y == doctest::Approx(-1.0f));
}

TEST_CASE("play camera: an orthographic one cannot be played")
{
    Scene  scene;
    Entity camera = add_camera(scene, {});
    camera.get_component<CameraComponent>().camera.set_orthographic(10.0f, 0.1f, 100.0f);
    CHECK_FALSE(scene.get_primary_camera_data(1.0f));
}

TEST_CASE("play camera: which camera a view shows")
{
    Scene scene;
    add_camera(scene, {1.0f, 2.0f, 3.0f});

    const ViewChoice editing = choose_view(scene, false, false, k_editor, 1.0f);
    CHECK_FALSE(editing.game_view);
    CHECK(editing.camera.position.x == 9.0f);

    const ViewChoice playing = choose_view(scene, true, false, k_editor, 1.0f);
    CHECK(playing.game_view);
    CHECK(playing.camera.position.x == 1.0f);

    const ViewChoice ejected = choose_view(scene, true, true, k_editor, 1.0f);
    CHECK_FALSE(ejected.game_view);
    CHECK(ejected.camera.position.x == 9.0f);
    CHECK_FALSE(ejected.no_camera);

    Scene            empty;
    const ViewChoice without = choose_view(empty, true, false, k_editor, 1.0f);
    CHECK_FALSE(without.game_view);
    CHECK(without.no_camera);
    CHECK(without.camera.position.x == 9.0f);
}

TEST_CASE("play camera: the choice names the camera it looks through")
{
    Scene      scene;
    Entity     first = add_camera(scene, {1.0f, 0.0f, 0.0f});
    const UUID id    = first.get_component<IDComponent>().id;
    CHECK(choose_view(scene, false, false, k_editor, 1.0f).source == UUID(UUID::s_invalid));
    CHECK(choose_view(scene, true, false, k_editor, 1.0f).source == id);

    first.get_component<CameraComponent>().is_primary = false;
    Entity second                                     = add_camera(scene, {2.0f, 0.0f, 0.0f});
    CHECK(choose_view(scene, true, false, k_editor, 1.0f).source == second.get_component<IDComponent>().id);
}
