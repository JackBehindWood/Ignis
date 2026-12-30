#pragma once

#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "Ignis/Rendering/RenderGraph/RGBindingSet.h"

namespace Ignis
{

class RGBuilder;
class RGBlackboard;
class SceneView;
struct RenderScene;

struct PipelineContext
{
    const Path& shaders; // the engine's shader root

    // Null, after logging why, when the shader does not compile.
    SharedPtr<ComputePipelineEntry> compute(const char* file, const char* entry = "CSMain") const;
};

// What a view has to produce because a module asks for it.
struct ViewRequest
{
    const SceneView&   view;
    const RenderScene& scene;
    bool               flat_depth = false; // single sampled depth at AfterGeometry
};

struct RecordContext
{
    SceneView&         view;
    const RenderScene& scene;
    RGBuilder&         builder;
    RGBlackboard&      blackboard; // the view's
};

// On the view's blackboard: the core's images. A module drawing over the picture replaces color.
struct SurfaceImages
{
    RGTextureHandle color;
    RGTextureHandle flat_depth; // only when asked for
};

// What the provider of a role hands to whoever shades.
template <typename Role>
struct Published
{
    RGBindingSet bindings;
};

} // namespace Ignis
