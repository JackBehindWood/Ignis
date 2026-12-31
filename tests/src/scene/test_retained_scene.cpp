#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Resources/RenderMesh.h"
#include "Ignis/Scene/Components/Components.h"
#include "Ignis/Scene/Entity.h"
#include "Ignis/Scene/SceneExtractor.h"

using namespace Ignis;

namespace
{

constexpr uint64_t k_mesh  = 0x5EED;
constexpr uint64_t k_other = 0x5EEE;

Entity add_object(Scene& scene, const Math::Vec3f& position)
{
    Entity entity                                         = scene.create_entity("object");
    entity.add_component<MeshRendererComponent>().mesh_id = AssetID(k_mesh);
    entity.add_component<MaterialComponent>();
    entity.add_component<TransformComponent>().position = position;
    return entity;
}

template <typename T>
bool same_bytes(const Vector<T>& a, const Vector<T>& b)
{
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
}

} // namespace

TEST_CASE("A retained extract equals a fresh one after every kind of edit")
{
    IgnisTests::init_renderer();
    Renderer::get_resource_cache().register_mesh(k_mesh, RenderMesh::create_batched({0.0f, 0.0f, 0.0f}, 1.0f, {}));
    Renderer::get_resource_cache().register_mesh(k_other, RenderMesh::create_batched({0.0f, 1.0f, 0.0f}, 2.0f, {}));

    const CameraData camera = CameraData::from_matrices(
        Math::look_at(Math::Vec3f{0.0f, 0.0f, 0.0f}, Math::Vec3f{0.0f, 0.0f, 1.0f}, Math::Vec3f{0.0f, 1.0f, 0.0f}),
        Math::perspective(Math::radians(90.0f), 1.0f, 0.1f, 100.0f), {0.0f, 0.0f, 0.0f});

    Scene  scene;
    Entity first  = add_object(scene, {0.0f, 0.0f, 10.0f});
    Entity second = add_object(scene, {3.0f, 0.0f, 10.0f});

    SceneExtractor retained;
    uint64_t       seen = 0;

    // Returns how many caster spheres the edit reported.
    const auto check = [&]
    {
        retained.prepare(scene);
        const RenderScene& a = retained.extract(scene, camera);
        SceneExtractor     fresh;
        fresh.prepare(scene);
        const RenderScene& b = fresh.extract(scene, camera);

        CHECK(same_bytes(a.instance_data, b.instance_data));
        CHECK(same_bytes(a.cull_proxies, b.cull_proxies));
        CHECK(same_bytes(a.materials, b.materials));
        CHECK(same_bytes(a.draw_groups, b.draw_groups));
        CHECK(a.caster_proxies.size() == b.caster_proxies.size());
        CHECK(a.fwd_proxies.size() == b.fwd_proxies.size());

        size_t changes = 0;
        for (const SceneChange& change : a.changes)
        {
            changes += change.version > seen ? 1u : 0u;
        }
        seen = a.table_version;
        return changes;
    };

    check();
    check();
    CHECK(check() == 0);

    first.get_component<TransformComponent>().position.x = 1.0f;
    CHECK(check() == 1);
    CHECK(check() == 0);

    first.get_component<TransformComponent>().scale = {-1.0f, 1.0f, 1.0f};
    CHECK(check() == 1);

    Entity third = add_object(scene, {-3.0f, 0.0f, 10.0f});
    CHECK(check() == 1);
    check();

    second.get_component<MeshRendererComponent>().is_visible = false;
    CHECK(check() == 1);

    third.get_component<MeshRendererComponent>().mesh_id = AssetID(k_other);
    CHECK(check() == 1);

    third.get_component<MaterialComponent>().roughness_factor = 0.9f;
    CHECK(check() == 0);

    first.get_component<MaterialComponent>().alpha_cutoff = 0.5f;
    CHECK(check() == 1);
    check();

    first.get_component<MaterialComponent>().alpha_cutoff = 0.25f;
    CHECK(check() == 1);

    scene.destroy_entity(third);
    CHECK(check() == 1);
}

TEST_CASE("A moved object carries where it was for one extract")
{
    IgnisTests::init_renderer();
    Renderer::get_resource_cache().register_mesh(k_mesh, RenderMesh::create_batched({0.0f, 0.0f, 0.0f}, 1.0f, {}));

    const CameraData camera = CameraData::from_matrices(
        Math::look_at(Math::Vec3f{0.0f, 0.0f, 0.0f}, Math::Vec3f{0.0f, 0.0f, 1.0f}, Math::Vec3f{0.0f, 1.0f, 0.0f}),
        Math::perspective(Math::radians(90.0f), 1.0f, 0.1f, 100.0f), {0.0f, 0.0f, 0.0f});

    Scene          scene;
    Entity         entity = add_object(scene, {0.0f, 0.0f, 10.0f});
    SceneExtractor extractor;
    extractor.prepare(scene);
    CHECK(extractor.extract(scene, camera).moved.empty());

    entity.get_component<TransformComponent>().position.x = 2.0f;
    CHECK(extractor.extract(scene, camera).moved.size() == 1);
    CHECK(extractor.extract(scene, camera).moved.empty());

    // A rebuild in the same frame as a move keeps the move.
    add_object(scene, {4.0f, 0.0f, 10.0f});
    entity.get_component<TransformComponent>().position.x = 3.0f;
    extractor.prepare(scene);
    CHECK(extractor.extract(scene, camera).moved.size() == 1);
}
