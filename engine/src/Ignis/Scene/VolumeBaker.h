#pragma once

#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "Ignis/Rendering/RayTracing/RayScene.h"
#include "SceneExtractor.h"

namespace Ignis
{

// Bakes every irradiance volume of a scene by ray tracing it, and hands the scene the result.
class VolumeBaker
{
public:
    // Between frames only, and it waits for the GPU. Without volumes, or a GPU that traces, the scene has no bake.
    void bake(Scene& scene);

private:
    SceneExtractor                  m_extractor;
    RayScene                        m_ray_scene;
    SharedPtr<ComputePipelineEntry> m_generate;
    SharedPtr<ComputePipelineEntry> m_shadow_rays;
    SharedPtr<ComputePipelineEntry> m_shade;
    SharedPtr<ComputePipelineEntry> m_blend;
    SharedPtr<ComputePipelineEntry> m_relocate;
};

} // namespace Ignis
