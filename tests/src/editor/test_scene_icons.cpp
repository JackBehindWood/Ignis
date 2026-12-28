#include <doctest/doctest.h>

#include <Ignis.h>
#include "Editing/SceneIcons.h"
#include "Editing/ViewportLogic.h"
#include <Ignis/Scene/Components/Components.h>

using namespace Ignis;

namespace
{

Entity place(Scene& scene, const char* name, Math::Vec3f position)
{
    Entity entity                                       = scene.create_entity(name);
    entity.add_component<TransformComponent>().position = position;
    return entity;
}

Entity click(const Vector<SceneIcon>& icons, Math::Vec2f mouse, Entity selected = {})
{
    const Math::Vec3f eye{0.0f, 0.0f, -5.0f};
    const Math::Mat4f view_projection =
        Math::perspective_reversed(1.0f, 1.0f, 0.1f, 100.0f) * Math::look_at(eye, Math::Vec3f{}, {0.0f, 1.0f, 0.0f});
    return pick_icon(icons, view_projection, {0.0f, 0.0f}, {200.0f, 200.0f}, mouse, selected);
}

} // namespace

TEST_CASE("scene icons: every light, camera and sky has one")
{
    Scene scene;
    place(scene, "sun", {}).add_component<DirectionalLightComponent>().color = {0.5f, 0.25f, 1.0f};
    place(scene, "point", {}).add_component<PointLightComponent>();
    place(scene, "spot", {}).add_component<SpotLightComponent>();
    place(scene, "camera", {}).add_component<CameraComponent>();
    place(scene, "sky", {}).add_component<SkyComponent>();
    place(scene, "plain", {});

    const Vector<SceneIcon> icons = scene_icons(scene);
    REQUIRE(icons.size() == 5);
    CHECK(std::ranges::count(icons, IconKind::Light, &SceneIcon::kind) == 3);
    CHECK(std::ranges::count(icons, IconKind::Camera, &SceneIcon::kind) == 1);
    CHECK(std::ranges::count(icons, IconKind::Sky, &SceneIcon::kind) == 1);
    CHECK(icons.front().tint.y == 0.25f);
}

TEST_CASE("scene icons: the nearest under the mouse is picked, then the one behind it")
{
    Scene             scene;
    const Entity      near_one = place(scene, "near", {0.0f, 0.0f, 0.2f});
    const Entity      far_one  = place(scene, "far", {0.0f, 0.0f, 0.8f});
    const Entity      aside    = place(scene, "aside", {1.5f, 0.0f, 0.5f});
    Vector<SceneIcon> icons;
    for (const Entity entity : {far_one, near_one, aside})
    {
        icons.push_back(
            {entity, Entity{entity}.get_component<TransformComponent>().position, IconKind::Light, {1, 1, 1}});
    }

    CHECK(click(icons, {100, 100}) == near_one);
    CHECK(click(icons, {100, 100}, near_one) == far_one);
    CHECK(click(icons, {100, 100}, far_one) == near_one);
    CHECK(click(icons, {150, 100}, near_one) == aside);
    CHECK_FALSE(click(icons, {100, 140}).is_valid());
}

TEST_CASE("scene icons: a line that runs behind the camera is cut, not dropped")
{
    const Math::Vec3f eye{};
    const CameraData  camera =
        CameraData::from_matrices(Math::look_at(eye, Math::Vec3f{0.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 0.0f}),
                                  Math::perspective_reversed(1.0f, 1.0f, 0.1f, 100.0f), eye);
    const auto cut =
        project_segment(camera.view_projection, {1.0f, 0.0f, 5.0f}, {1.0f, 0.0f, -5.0f}, {0, 0}, {100, 100});
    REQUIRE(cut);
    CHECK_FALSE(project_segment(camera.view_projection, {0, 0, -1.0f}, {0, 0, -2.0f}, {0, 0}, {100, 100}));
}

TEST_CASE("scene icons: a camera is drawn as its frustum")
{
    Scene  scene;
    Entity camera = place(scene, "camera", {0.0f, 0.0f, 0.0f});
    camera.add_component<CameraComponent>().camera.set_perspective(90.0f, 1.0f, 10.0f);

    const Vector<ShapeSegment> lines = entity_shapes(camera, 2.0f, 2.0f);
    // Near and far rectangles, the edges between them and the up marker.
    REQUIRE(lines.size() == 4 + 4 + 4 + 3);
    Math::Vec3f reach{};
    for (const ShapeSegment& line : lines)
    {
        reach.x = Math::max(reach.x, line.a.x);
        reach.z = Math::max(reach.z, line.a.z);
    }
    CHECK(reach.z == doctest::Approx(4.0f)); // cut short of the far plane at 10
    CHECK(reach.x == doctest::Approx(8.0f));
}
