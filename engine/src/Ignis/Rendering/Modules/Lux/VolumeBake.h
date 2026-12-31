#pragma once

#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "ProbeVolumes.h"

namespace Ignis
{

struct RenderScene;

// Ray traces what the probes of a scene's irradiance volumes see.
class VolumeBake
{
public:
    // Between frames only, and it waits for the GPU. Null without volumes or a GPU that traces.
    SharedPtr<ProbeVolumes> bake(const RenderScene& rs);

private:
    SharedPtr<ComputePipelineEntry> m_generate;
    SharedPtr<ComputePipelineEntry> m_shadow_rays;
    SharedPtr<ComputePipelineEntry> m_shade;
    SharedPtr<ComputePipelineEntry> m_blend;
    SharedPtr<ComputePipelineEntry> m_relocate;
};

} // namespace Ignis
