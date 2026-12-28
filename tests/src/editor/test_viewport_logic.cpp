#include <doctest/doctest.h>

#include <Ignis.h>
#include <Ignis/Scene/Components/Components.h>

#include "Editing/ViewportLogic.h"

using namespace Ignis;

TEST_CASE("viewport: the nearest entity the ray meets is picked")
{
    Scene      scene;
    const auto place = [&](const char* name, float z, AssetID mesh)
    {
        Entity entity                                         = scene.create_entity(name);
        entity.add_component<TransformComponent>().position   = {0.0f, 0.0f, z};
        entity.add_component<MeshRendererComponent>().mesh_id = mesh;
        return entity;
    };
    const Entity near_one = place("near", 5.0f, AssetID{1});
    place("far", 10.0f, AssetID{1});
    place("unloaded", 2.0f, AssetID{2});
    const auto radius = [](AssetID mesh) { return mesh == AssetID{1} ? Optional<float>{1.0f} : NullOpt; };

    CHECK(pick_entity(scene, {{0, 0, 0}, {0, 0, 2}}, radius) == near_one);
    CHECK(pick_entity(scene, {{0, 0, 5}, {0, 0, 1}}, radius) == near_one);
    CHECK_FALSE(pick_entity(scene, {{0, 0, 0}, {0, 1, 0}}, radius).is_valid());
}

TEST_CASE("viewport: each light has its own outline")
{
    Scene  scene;
    Entity entity = scene.create_entity("L");
    entity.add_component<TransformComponent>();
    CHECK(light_shapes(entity).empty());

    entity.add_component<PointLightComponent>();
    CHECK(light_shapes(entity).size() == 3 * 48);
    entity.remove_component<PointLightComponent>();

    entity.add_component<SpotLightComponent>();
    const auto spot = light_shapes(entity);
    CHECK(spot.size() == 2 * (48 + 4));
    CHECK(std::ranges::count_if(spot, &LightSegment::inner) == 48 + 4);
    entity.remove_component<SpotLightComponent>();

    entity.add_component<DirectionalLightComponent>();
    CHECK(light_shapes(entity).size() == 5);
}

TEST_CASE("viewport: a point behind the camera does not project")
{
    const Math::Mat4f identity = Math::Mat4f::identity();
    const auto        centre   = project_to_screen(identity, {0, 0, 0}, {10, 20}, {200, 100}, 0.0f);
    REQUIRE(centre);
    CHECK(centre->x == doctest::Approx(110.0f));
    CHECK(centre->y == doctest::Approx(70.0f));
    CHECK_FALSE(project_to_screen(identity, {0, 0, 0}, {0, 0}, {1, 1}, 2.0f));
}

TEST_CASE("viewport: a camera snap turns the short way and ends on its target")
{
    CameraSnap snap;
    CHECK_FALSE(snap.tick(1.0f));

    // Face 0 is +X, at yaw 180.
    snap.start(0, -170.0f, 0.0f);
    const auto half = snap.tick(0.1f);
    REQUIRE(half);
    CHECK(half->x == doctest::Approx(-175.0f));
    const auto done = snap.tick(1.0f);
    REQUIRE(done);
    CHECK(done->x == doctest::Approx(-180.0f));
    CHECK_FALSE(snap.tick(1.0f));

    snap.start(2, 0.0f, 0.0f);
    snap.cancel();
    CHECK_FALSE(snap.tick(0.1f));
}

TEST_CASE("viewport: the drop hint prefers a mesh")
{
    AssetKindRegistry kinds;
    kinds.of(AssetKind::Mesh)    = {{}, [](const Path&) {}, "spawn"};
    kinds.of(AssetKind::Texture) = {{}, [](const Path&) {}, "paint"};

    AssetDragPayload payload{};
    payload.count         = 2;
    payload.items[0].kind = AssetKind::Texture;
    payload.items[1].kind = AssetKind::Mesh;
    CHECK(String(viewport_drop_hint(payload, kinds)) == "spawn");
    payload.count = 1;
    CHECK(String(viewport_drop_hint(payload, kinds)) == "paint");
    payload.items[0].kind = AssetKind::Scene;
    CHECK(viewport_drop_hint(payload, kinds) == nullptr);
}
