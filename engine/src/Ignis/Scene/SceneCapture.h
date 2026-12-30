#pragma once

#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "Ignis/Rendering/Pipeline/SceneRenderer.h"
#include "SceneExtractor.h"

namespace Ignis
{

// Renders what surrounds a point into a cube, prefiltered for reflections: radiance in scene units, alpha 0 where the
// sky shows.
class SceneCapture
{
public:
    // Between frames only. `cubes` is a cube or cube array, RGBA16Float with storage; `cube` picks within it.
    void capture(Scene& scene, const Math::Vec3f& position, GRITexture2D* cubes, uint32_t cube = 0);

private:
    void create_resources(uint32_t size);

    SceneExtractor                  m_extractor;
    SceneRenderer                   m_renderer;
    SceneView                       m_view;
    GRITexture2DPtr                 m_radiance; // what was seen, before filtering
    SharedPtr<ComputePipelineEntry> m_face;
    SharedPtr<ComputePipelineEntry> m_prefilter;
};

} // namespace Ignis
