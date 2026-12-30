#pragma once

#include "Ignis/Rendering/Resources/ScreenPipelines.h"

namespace Ignis
{

struct BouncePipelines
{
    AmbientPipelines                ambient;
    DenoisePipelines                denoise;
    ReflectionPipelines             reflections;
    SharedPtr<ComputePipelineEntry> debug;
};

} // namespace Ignis
