#include <Ignis/Rendering/Resources/PrimitiveMeshes.h>
#include <doctest/doctest.h>

#include <Ignis.h>
#include <Ignis/Scene/Components/Components.h>

#include "Editing/ViewportLogic.h"

using namespace Ignis;

namespace
{

// A primitive as the geometry batcher would hold it, optionally moved off its origin.
struct PickMesh
{
    Vector<MeshVertex> vertices;
    Vector<uint32_t>   indices;
    MeshGeometry       geometry;

    explicit PickMesh(PrimitiveShape shape, Math::Vec3f offset = {})
    {
        const PrimitiveGeometry made = make_primitive(shape);
        for (const PrimitiveVertex& v : made.vertices)
        {
            MeshVertex vertex{};
            vertex.px = v.px + offset.x;
            vertex.py = v.py + offset.y;
            vertex.pz = v.pz + offset.z;
            vertices.push_back(vertex);
        }
        indices  = made.indices;
        geometry = make_geometry(vertices.data(), static_cast<uint32_t>(vertices.size()), indices.data(),
                                 static_cast<uint32_t>(indices.size()));
    }
};

struct PickScene
{
    Scene    scene;
    PickMesh cube{PrimitiveShape::Cube};
    PickMesh sphere{PrimitiveShape::Sphere};
    PickMesh offset{PrimitiveShape::Cube, {5.0f, 0.0f, 0.0f}};

    Entity place(AssetID mesh, Math::Vec3f position, Math::Vec3f scale = {1.0f, 1.0f, 1.0f})
    {
        Entity entity                                         = scene.create_entity("mesh");
        auto&  transform                                      = entity.add_component<TransformComponent>();
        transform.position                                    = position;
        transform.scale                                       = scale;
        entity.add_component<MeshRendererComponent>().mesh_id = mesh;
        return entity;
    }

    Entity pick(Math::Vec3f origin, Math::Vec3f dir)
    {
        return pick_entity(scene, {origin, dir},
                           [&](AssetID id) -> Optional<MeshGeometry>
                           {
                               if (id == AssetID{1})
                               {
                                   return cube.geometry;
                               }
                               if (id == AssetID{2})
                               {
                                   return sphere.geometry;
                               }
                               return id == AssetID{3} ? Optional<MeshGeometry>{offset.geometry} : NullOpt;
                           });
    }
};

} // namespace

TEST_CASE("viewport: the nearest mesh the ray meets is picked")
{
    PickScene    s;
    const Entity near_one = s.place(AssetID{1}, {0.0f, 0.0f, 5.0f});
    s.place(AssetID{1}, {0.0f, 0.0f, 10.0f});
    s.place(AssetID{9}, {0.0f, 0.0f, 2.0f}); // not loaded

    CHECK(s.pick({0, 0, 0}, {0, 0, 2}) == near_one);
    CHECK(s.pick({0, 0, 5}, {0, 0, 1}) == near_one);
    CHECK_FALSE(s.pick({0, 0, 0}, {0, 1, 0}).is_valid());
}

TEST_CASE("viewport: a large floor does not take the clicks around it")
{
    PickScene         s;
    const Entity      floor  = s.place(AssetID{1}, {0.0f, -0.1f, 0.0f}, {20.0f, 0.2f, 16.0f});
    const Entity      sphere = s.place(AssetID{2}, {0.0f, 0.5f, 0.0f});
    const Math::Vec3f eye{0.0f, 5.0f, -10.0f};

    CHECK(s.pick(eye, Math::Vec3f{0.0f, 0.5f, 0.0f} - eye) == sphere);
    CHECK(s.pick(eye, Math::Vec3f{4.0f, 0.0f, 0.0f} - eye) == floor);
    CHECK_FALSE(s.pick(eye, {0.0f, 1.0f, 0.2f}).is_valid());
}

TEST_CASE("viewport: a turned, mirrored or off-centre mesh is picked where it is drawn")
{
    PickScene s;
    Entity    plank                                    = s.place(AssetID{1}, {0.0f, 0.0f, 0.0f}, {6.0f, 0.2f, 0.2f});
    plank.get_component<TransformComponent>().rotation = Math::Quatf{0.0f, 0.0f, 0.70710678f, 0.70710678f};
    CHECK(s.pick({0.0f, 2.5f, -5.0f}, {0, 0, 1}) == plank);
    CHECK_FALSE(s.pick({2.5f, 0.0f, -5.0f}, {0, 0, 1}).is_valid());

    const Entity mirrored = s.place(AssetID{3}, {0.0f, 10.0f, 0.0f}, {-1.0f, 1.0f, 1.0f});
    CHECK(s.pick({-5.0f, 10.0f, -5.0f}, {0, 0, 1}) == mirrored);
    CHECK_FALSE(s.pick({0.0f, 10.0f, -5.0f}, {0, 0, 1}).is_valid());

    Entity hidden                                            = s.place(AssetID{1}, {0.0f, 20.0f, 0.0f});
    hidden.get_component<MeshRendererComponent>().is_visible = false;
    CHECK_FALSE(s.pick({0.0f, 20.0f, -5.0f}, {0, 0, 1}).is_valid());
}

TEST_CASE("viewport: the ray through a pixel passes through what projects there")
{
    const Math::Vec3f eye{1.0f, 2.0f, -6.0f};
    const CameraData  camera = CameraData::from_matrices(Math::look_at(eye, Math::Vec3f{}, {0.0f, 1.0f, 0.0f}),
                                                         Math::perspective_reversed(1.0f, 1.5f, 0.1f, 100.0f), eye);
    const Math::Vec3f point{0.7f, -0.3f, 1.2f};
    const auto        screen = project_to_screen(camera.view_projection, point, {10, 20}, {300, 200}, 0.0f);
    REQUIRE(screen);

    const Ray         ray   = screen_to_ray(camera, *screen, {10, 20}, {300, 200});
    const Math::Vec3f along = Math::normalized(point - ray.origin);
    CHECK(Math::normalized(ray.dir).dot(along) == doctest::Approx(1.0f));
}

TEST_CASE("viewport: each light has its own outline")
{
    Scene  scene;
    Entity entity = scene.create_entity("L");
    entity.add_component<TransformComponent>();
    CHECK(entity_shapes(entity).empty());

    entity.add_component<PointLightComponent>();
    CHECK(entity_shapes(entity).size() == 6 * 48);
    entity.remove_component<PointLightComponent>();

    entity.add_component<SpotLightComponent>();
    const auto spot = entity_shapes(entity);
    CHECK(spot.size() == 3 * 48 + 4 + 1);
    CHECK(std::ranges::count_if(spot, &ShapeSegment::inner) == 2 * 48 + 1);
    entity.remove_component<SpotLightComponent>();

    entity.add_component<DirectionalLightComponent>();
    CHECK(entity_shapes(entity).size() == 5 + 48 + 4);
}

TEST_CASE("viewport: a camera draws a short frustum however far it sees")
{
    Scene  scene;
    Entity entity = scene.create_entity();
    entity.add_component<CameraComponent>().camera.set_perspective(60.0f, 0.1f, 200.0f);
    const auto lines = entity_shapes(entity);
    REQUIRE_FALSE(lines.empty());
    for (const ShapeSegment& line : lines)
    {
        CHECK(line.a.z <= 4.01f);
        CHECK(line.b.z <= 4.01f);
    }
}

TEST_CASE("viewport: a ring turns the way the mouse goes round it")
{
    const Math::Mat4f view = Math::look_at<float>({0, 0, -5}, {0, 0, 0}, {0, 1, 0});
    const Math::Mat4f vp   = Math::perspective_reversed(Math::radians(60.0f), 1.0f, 0.1f, 100.0f) * view;
    for (const float side : {1.0f, -1.0f})
    {
        // Clockwise on screen takes the point right of the centre downwards.
        const Math::Vec3f axis{0, 0, side};
        const auto        turned =
            Math::Quatf::from_axis_angle(axis, ring_turn(0.2f, axis, {0, 0, 1})).rotate({1.0f, 0.0f, 0.0f});
        const auto point = project_to_screen(vp, turned, {0, 0}, {100, 100}, 0.0f);
        REQUIRE(point);
        CHECK(point->y > 50.0f);
    }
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
