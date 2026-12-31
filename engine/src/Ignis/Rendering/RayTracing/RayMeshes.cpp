#include "igpch.h"
#include "RayMeshes.h"
#include "Ignis/Math/MeshVertex.h"
#include "Ignis/Rendering/Core/RenderSystem.h"

namespace Ignis
{

bool RayMeshes::sync()
{
    const uint32_t revision = StaticGeometryBatcher::get().get_revision();
    if (m_revision == revision)
    {
        return false;
    }
    // A registration may have replaced vertices in place.
    m_meshes.clear();
    m_revision = revision;
    return true;
}

GRIAccelerationStructure* RayMeshes::get(const MeshSlot& slot)
{
    const uint64_t key = (static_cast<uint64_t>(slot.first_index) << 32) | static_cast<uint32_t>(slot.base_vertex);
    GRIAccelerationStructurePtr& mesh = m_meshes[key];
    if (!mesh)
    {
        const StaticGeometryBatcher& batcher = StaticGeometryBatcher::get();
        mesh                                 = RenderSystem::get_gri()->create_mesh_acceleration_structure(
            {batcher.get_global_vb(), static_cast<uint32_t>(sizeof(MeshVertex)), batcher.get_global_ib(),
             slot.first_index, slot.index_count, slot.base_vertex});
    }
    return mesh.get();
}

void RayMeshes::clear()
{
    m_meshes.clear();
    m_revision = 0;
}

} // namespace Ignis
