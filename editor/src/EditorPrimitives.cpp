#include "edpch.h"
#include "EditorPrimitives.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Resources/PrimitiveMeshes.h"
#include "Ignis/Rendering/Resources/RenderMesh.h"
#include "Ignis/Rendering/Resources/StaticGeometryBatcher.h"

namespace Ignis
{

namespace
{

void register_prim(int index)
{
    const PrimitiveGeometry geometry = make_primitive(static_cast<PrimitiveShape>(index));

    const uint64_t       key         = EditorPrimitives::prim_mesh_key(index);
    const auto*          verts       = geometry.vertices.data();
    const uint32_t       byte_size   = static_cast<uint32_t>(geometry.vertices.size() * sizeof(PrimitiveVertex));
    const uint32_t       index_count = static_cast<uint32_t>(geometry.indices.size());
    const Math::Vec3f    center      = {0.0f, 0.0f, 0.0f};
    RenderResourceCache& cache       = Renderer::get_resource_cache();

    const MeshSlot slot =
        StaticGeometryBatcher::get().register_mesh(key, verts, byte_size, geometry.indices.data(), index_count);
    cache.register_mesh(key, RenderMesh::create_batched(center, geometry.bounds_radius, slot));
    cache.register_mesh(EditorPrimitives::thumbnail_mesh_key(key),
                        RenderMesh::create(verts, byte_size, geometry.indices.data(), index_count,
                                           GRIIndexFormat::Uint32, center, geometry.bounds_radius));
}

} // namespace

static const char* k_prim_names[] = {"Triangle", "Plane", "Cube", "Circle", "Sphere", "Pyramid"};

static Entity spawn_prim(Scene& scene, int idx, StringView name)
{
    const StringView resolved = name.empty() ? StringView(k_prim_names[idx]) : name;
    Entity           e        = scene.create_entity(resolved);

    TransformComponent trans;
    e.add_component<TransformComponent>(trans);

    MeshRendererComponent mrc;
    mrc.mesh_id = AssetID{EditorPrimitives::prim_mesh_key(idx)};
    e.add_component<MeshRendererComponent>(mrc);

    e.add_component<MaterialComponent>();

    return e;
}

Entity EditorPrimitives::spawn(Scene& scene, PrimShape shape, StringView name)
{
    return spawn_prim(scene, static_cast<int>(shape), name);
}

Entity EditorPrimitives::spawn_cube(Scene& scene)
{
    return spawn_prim(scene, 2, {});
}
Entity EditorPrimitives::spawn_sphere(Scene& scene)
{
    return spawn_prim(scene, 4, {});
}
Entity EditorPrimitives::spawn_quad(Scene& scene)
{
    return spawn_prim(scene, 1, {});
}
Entity EditorPrimitives::spawn_pyramid(Scene& scene)
{
    return spawn_prim(scene, 5, {});
}

void EditorPrimitives::init()
{
    for (int index = 0; index < static_cast<int>(std::size(k_prim_names)); ++index)
    {
        register_prim(index);
    }
}

} // namespace Ignis
