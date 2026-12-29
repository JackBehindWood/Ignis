#pragma once

#include "RenderMesh.h"
#include "Ignis/Math/MeshVertex.h"
#include "RangeAllocator.h"
#include "Ignis/Rendering/GRI/GRIResource.h"
#include "Ignis/Rendering/GRI/GRIDefinitions.h"

namespace Ignis
{

class StaticGeometryBatcher
{
public:
    static StaticGeometryBatcher& get()
    {
        static StaticGeometryBatcher s_instance;
        return s_instance;
    }

    // A key seen before has its geometry replaced; other meshes keep their slots.
    MeshSlot register_mesh(uint64_t key, const void* vertex_data, uint32_t vertex_byte_size, const uint32_t* index_data,
                           uint32_t index_count);
    void     flush_to_gpu();
    // Valid until the next register_mesh.
    Optional<MeshGeometry> get_geometry(uint64_t key) const;

    // Changes with every registration, which may replace a mesh's vertices in place.
    uint32_t get_revision() const
    {
        return m_revision;
    }
    bool has_mesh(uint64_t key) const
    {
        return m_slots.find(key) != m_slots.end();
    }
    GRIBuffer* get_global_vb() const
    {
        return m_vb.get();
    }
    GRIBuffer* get_global_ib() const
    {
        return m_ib.get();
    }

private:
    StaticGeometryBatcher() = default;

    uint32_t m_revision = 0;

    struct Entry
    {
        MeshSlot    slot;
        uint32_t    vertex_count;
        Math::Vec3f min;
        Math::Vec3f max;
    };

    UnorderedMap<uint64_t, Entry> m_slots;
    RangeAllocator                m_vertex_ranges;
    RangeAllocator                m_index_ranges;
    Vector<uint8_t>               m_vertices;
    Vector<uint32_t>              m_indices;
    GRIBufferPtr                  m_vb;
    GRIBufferPtr                  m_ib;
    bool                          m_dirty = false;
};

} // namespace Ignis
