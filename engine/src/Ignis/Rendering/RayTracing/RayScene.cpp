#include "igpch.h"
#include "RayScene.h"
#include "Ignis/Foundation/RuntimePathId.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"

namespace Ignis
{

GRIAccelerationStructure* RayScene::update(const RenderScene& rs)
{
    if (m_meshes.sync())
    {
        m_hash = 0;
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
        if (GRIAccelerationStructure* mesh = m_meshes.get(proxy.slot))
        {
            instances.push_back({rs.instance_data[proxy.entity_index].world_matrix, mesh, proxy.entity_index});
        }
    }
    m_scene = instances.empty() ? GRIAccelerationStructurePtr{} : RenderSystem::get_gri()->create_ray_scene(instances);
    return m_scene.get();
}

void RayScene::clear()
{
    m_scene = {};
    m_meshes.clear();
    m_hash = 0;
}

} // namespace Ignis
