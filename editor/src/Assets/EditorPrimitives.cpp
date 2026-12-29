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

void EditorPrimitives::init()
{
    for (int index = 0; index < EditorPrimitives::prim_count(); ++index)
    {
        register_prim(index);
    }

    const PrimitiveGeometry sphere = make_sphere(64, 128);
    const MeshSlot          slot   = StaticGeometryBatcher::get().register_mesh(
        k_preview_sphere_key, sphere.vertices.data(),
        static_cast<uint32_t>(sphere.vertices.size() * sizeof(PrimitiveVertex)), sphere.indices.data(),
        static_cast<uint32_t>(sphere.indices.size()));
    Renderer::get_resource_cache().register_mesh(k_preview_sphere_key,
                                                 RenderMesh::create_batched({}, sphere.bounds_radius, slot));
}

} // namespace Ignis
