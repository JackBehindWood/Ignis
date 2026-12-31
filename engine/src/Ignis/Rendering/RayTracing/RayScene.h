#pragma once

#include "RayMeshes.h"

namespace Ignis
{

struct RenderScene;

// The placed instances of a RenderScene's opaque meshes, built again only when they change. A hit's instance is the
// index into RenderScene::instance_data. The renderer keeps one for all that trace.
class RayScene
{
public:
    // Null where nothing can be traced. A new mesh waits for the GPU; placing them again does not.
    GRIAccelerationStructure* update(const RenderScene& rs);
    void                      clear();

private:
    RayMeshes                   m_meshes;
    GRIAccelerationStructurePtr m_scene;
    uint64_t                    m_hash = 0;
};

} // namespace Ignis
