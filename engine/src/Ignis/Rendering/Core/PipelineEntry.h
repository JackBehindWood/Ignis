#pragma once

#include "Ignis/Rendering/GRI/GRIResource.h"
#include "Ignis/Rendering/Shaders/RenderShader.h"
#include "Ignis/Rendering/Shaders/MergedPipelineReflection.h"

namespace Ignis
{
// Shared by every material using the pipeline, so a shader recompile reaches all of them.
class PipelineEntry : public RefCounted
{
public:
    GRIPipelineStatePtr      pso;
    MergedPipelineReflection layout;
    SharedPtr<RenderShader>  vs;
    SharedPtr<RenderShader>  ps;
};

class ComputePipelineEntry : public RefCounted
{
public:
    GRIComputePipelineStatePtr pso;
    MergedPipelineReflection   layout;
    SharedPtr<RenderShader>    cs;
};
} // namespace Ignis
