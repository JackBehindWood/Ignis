#include "igpch.h"
#include "RayScene.h"
#include "Ignis/Foundation/RuntimePathId.h"
#include "Ignis/Math/MeshVertex.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Resources/StaticGeometryBatcher.h"

namespace Ignis
{

GRIAccelerationStructure* RayScene::update(const RenderScene& rs)
{
    const StaticGeometryBatcher& batcher = StaticGeometryBatcher::get();
    if (m_revision != batcher.get_revision())
    {
        // A registration may have replaced vertices in place.
        m_meshes.clear();
        m_revision = batcher.get_revision();
        m_hash     = 0;
    }

    uint64_t   hash = rs.caster_proxies.size();
    const auto mix  = [&hash](const void* data, size_t size)
    { hash = hash * 0x100000001B3ull ^ RuntimePathId::fnv1a({static_cast<const char*>(data), size}); };
    for (const DrawProxy& proxy : rs.caster_proxies)
    {
        mix(&proxy.slot, sizeof(proxy.slot));
        mix(&proxy.entity_index, sizeof(proxy.entity_index));
        mix(&rs.instance_data[proxy.entity_index].world_matrix, sizeof(Math::Mat4f));
    }
    if (hash == m_hash)
    {
        return m_scene.get();
    }
    m_hash = hash;

    Vector<GRIRayInstance> instances;
    instances.reserve(rs.caster_proxies.size());
    for (const DrawProxy& proxy : rs.caster_proxies)
    {
        const uint64_t key =
            (static_cast<uint64_t>(proxy.slot.first_index) << 32) | static_cast<uint32_t>(proxy.slot.base_vertex);
        GRIAccelerationStructurePtr& mesh = m_meshes[key];
        if (!mesh)
        {
            mesh = RenderSystem::get_gri()->create_mesh_acceleration_structure(
                {batcher.get_global_vb(), static_cast<uint32_t>(sizeof(MeshVertex)), batcher.get_global_ib(),
                 proxy.slot.first_index, proxy.slot.index_count, proxy.slot.base_vertex});
        }
        if (mesh)
        {
            instances.push_back({rs.instance_data[proxy.entity_index].world_matrix, mesh, proxy.entity_index});
        }
    }
    m_scene = instances.empty() ? GRIAccelerationStructurePtr{} : RenderSystem::get_gri()->create_ray_scene(instances);
    return m_scene.get();
}

} // namespace Ignis
