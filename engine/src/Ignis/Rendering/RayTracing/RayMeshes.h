#pragma once

#include "Ignis/Rendering/GRI/GRIRayTracing.h"
#include "Ignis/Rendering/Resources/StaticGeometryBatcher.h"

namespace Ignis
{

// An acceleration structure for each mesh of the batched geometry that has been asked for.
class RayMeshes
{
public:
    // True when the geometry changed and all were dropped.
    bool sync();
    // Null where it cannot be built. Building waits for the GPU.
    GRIAccelerationStructure* get(const MeshSlot& slot);
    void                      clear();

private:
    UnorderedMap<uint64_t, GRIAccelerationStructurePtr> m_meshes;       // by first index and base vertex
    uint32_t                                            m_revision = 0; // of the batcher's geometry
};

} // namespace Ignis
