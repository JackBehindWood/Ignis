#pragma once

#include "Ignis/Rendering/GRI/GRIRayTracing.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"

namespace Ignis
{

// The acceleration structures of a RenderScene's opaque meshes, built again only when they change. A hit's instance
// is the index into RenderScene::instance_data.
class RayScene
{
public:
    // Null where nothing can be traced. Builds wait for the GPU.
    GRIAccelerationStructure* update(const RenderScene& rs);

private:
    UnorderedMap<uint64_t, GRIAccelerationStructurePtr> m_meshes; // by first index and base vertex
    GRIAccelerationStructurePtr                         m_scene;
    uint64_t                                            m_hash     = 0;
    uint32_t                                            m_revision = 0; // of the batcher's geometry
};

} // namespace Ignis
