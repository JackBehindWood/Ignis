#include "igpch.h"
#include "Ignis/Math/MeshVertex.h"
#include "StaticGeometryBatcher.h"
#include "Ignis/Rendering/Core/RenderSystem.h"

namespace Ignis
{

static constexpr uint32_t k_vertex_stride = sizeof(MeshVertex);

MeshSlot StaticGeometryBatcher::register_mesh(uint64_t key, const void* vertex_data, uint32_t vertex_byte_size,
                                              const uint32_t* index_data, uint32_t index_count)
{
    ++m_revision;
    if (const auto it = m_slots.find(key); it != m_slots.end())
    {
        const Entry& old = it->second;
        m_vertex_ranges.release(static_cast<uint32_t>(old.slot.base_vertex), old.vertex_count);
        m_index_ranges.release(old.slot.first_index, old.slot.index_count);
    }

    const uint32_t vertex_count = vertex_byte_size / k_vertex_stride;

    MeshSlot slot;
    slot.base_vertex = static_cast<int32_t>(m_vertex_ranges.allocate(vertex_count));
    slot.first_index = m_index_ranges.allocate(index_count);
    slot.index_count = index_count;

    m_vertices.resize(static_cast<size_t>(m_vertex_ranges.end()) * k_vertex_stride);
    m_indices.resize(m_index_ranges.end());
    std::memcpy(m_vertices.data() + static_cast<size_t>(slot.base_vertex) * k_vertex_stride, vertex_data,
                vertex_byte_size);
    std::memcpy(m_indices.data() + slot.first_index, index_data, index_count * sizeof(uint32_t));

    const MeshGeometry geometry =
        make_geometry(static_cast<const MeshVertex*>(vertex_data), vertex_count, index_data, index_count);
    m_slots[key] = {slot, vertex_count, geometry.min, geometry.max};
    m_dirty      = true;
    return slot;
}

Optional<MeshGeometry> StaticGeometryBatcher::get_geometry(uint64_t key) const
{
    const auto it = m_slots.find(key);
    if (it == m_slots.end())
    {
        return NullOpt;
    }
    const Entry& entry = it->second;
    return MeshGeometry{reinterpret_cast<const MeshVertex*>(m_vertices.data()) + entry.slot.base_vertex,
                        m_indices.data() + entry.slot.first_index, entry.slot.index_count, entry.min, entry.max};
}

void StaticGeometryBatcher::flush_to_gpu()
{
    if (!m_dirty || m_vertices.empty())
    {
        return;
    }

    GRI* gri = RenderSystem::get_gri();

    GRIBufferDesc vb_desc;
    vb_desc.size  = static_cast<uint32_t>(m_vertices.size());
    vb_desc.usage = GRIBufferUsage::VertexBuffer;
    m_vb          = gri->create_buffer(vb_desc, m_vertices.data());

    GRIBufferDesc ib_desc;
    ib_desc.size  = static_cast<uint32_t>(m_indices.size() * sizeof(uint32_t));
    ib_desc.usage = GRIBufferUsage::IndexBuffer;
    m_ib          = gri->create_buffer(ib_desc, m_indices.data());

    m_dirty = false;
}

} // namespace Ignis
