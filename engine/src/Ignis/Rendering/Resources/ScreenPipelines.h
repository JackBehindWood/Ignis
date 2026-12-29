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

} // namespace Ignis
