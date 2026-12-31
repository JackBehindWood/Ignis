#pragma once

#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "Ignis/Rendering/GRI/GRIRayTracing.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "ProbeVolumes.h"

namespace Ignis
{

struct RenderScene;
struct ProbeUpdateParams;

// Ray traces what the probes of a scene's irradiance volumes see.
class VolumeBake
{
public:
    // Between frames only, and it waits for the GPU. Null without volumes or a GPU that traces.
    SharedPtr<ProbeVolumes> bake(const RenderScene& rs);
    // Traces a slice of the baked probes again and folds it into them, as passes of the frame.
    void update(RGBuilder& builder, const RenderScene& rs, const ProbeVolumes& volumes, RGBufferHandle data);

private:
    struct Traced // what the kernels read of the scene
    {
        GRIAccelerationStructure* scene = nullptr;
        GRIBufferPtr              instances, materials, lights;
        uint32_t                  light_count = 0;
    };

    bool prepare(const RenderScene& rs, uint32_t max_lights, Traced& out);
    void add_relocation(RGBuilder& builder, const Traced& traced, const ProbeUpdateParams& params, RGBufferHandle data,
                        GRIBuffer* previous);
    void add_update(RGBuilder& builder, const Traced& traced, const ProbeUpdateParams& params, RGBufferHandle data,
                    GRIBuffer* previous);

    SharedPtr<ComputePipelineEntry> m_generate;
    SharedPtr<ComputePipelineEntry> m_shadow_rays;
    SharedPtr<ComputePipelineEntry> m_shade;
    SharedPtr<ComputePipelineEntry> m_blend;
    SharedPtr<ComputePipelineEntry> m_relocate;
    uint32_t                        m_cursor = 0; // the next probe of the live update
    uint32_t                        m_frame  = 0;
    uint32_t                        m_cycle  = 0; // rounds of the probes so far
};

} // namespace Ignis
