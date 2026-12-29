#pragma once

#include "Ignis/Rendering/Core/PipelineEntry.h"

namespace Ignis
{

struct PyramidPipelines
{
    SharedPtr<ComputePipelineEntry> depth_base;
    SharedPtr<ComputePipelineEntry> depth_down;
    SharedPtr<ComputePipelineEntry> colour_base;
    SharedPtr<ComputePipelineEntry> colour_down;
};

struct AmbientPipelines
{
    SharedPtr<ComputePipelineEntry> march;
    SharedPtr<ComputePipelineEntry> upsample;
};

struct DenoisePipelines
{
    SharedPtr<ComputePipelineEntry> temporal;
    SharedPtr<ComputePipelineEntry> spatial;
};

} // namespace Ignis
