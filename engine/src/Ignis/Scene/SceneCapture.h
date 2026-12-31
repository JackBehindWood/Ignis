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
    // Captures reflection probes and hands the scene the result. Between frames only.
    void bake(Scene& scene, uint32_t size = 128);
    // Only the probes that are new or were moved; false when there is none.
    bool bake_changed(Scene& scene, uint32_t size = 128);

private:
    void create_resources(uint32_t size);
    bool bake(Scene& scene, uint32_t size, bool only_changed);

    SceneExtractor                  m_extractor;
    SceneRenderer                   m_renderer;
    SceneView                       m_view;
    GRITexture2DPtr                 m_radiance; // what was seen, before filtering
    SharedPtr<ComputePipelineEntry> m_face;
    SharedPtr<ComputePipelineEntry> m_prefilter;
};

} // namespace Ignis
