#pragma once

#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "Ignis/Rendering/RenderGraph/RGBindingSet.h"

namespace Ignis
{

class RGBuilder;
class RGBlackboard;
class Material;
class SceneView;
struct RenderScene;
struct RenderTargetLayout;
struct ShaderCompilerOptions;

struct PipelineContext
{
    const Path& shaders; // the engine's shader root
    uint32_t    samples; // of the scene targets

    // Null, after logging why, when the shader does not compile.
    SharedPtr<ComputePipelineEntry> compute(const char* file, const char* entry = "CSMain") const;
    // A pass over the whole target, without depth.
    SharedPtr<Material> fullscreen(const char* file, const ShaderCompilerOptions& options,
                                   const RenderTargetLayout& targets) const;
};

// What a view has to produce because a module asks for it.
struct ViewRequest
{
    SceneView&         view;
    const RenderScene& scene;
    bool               flat_depth       = false; // single sampled depth at AfterGeometry
    bool               flat_image_depth = false; // single sampled depth at Image
    bool               motion           = false; // motion vectors at Image
};

struct RecordContext
{
    SceneView&         view;
    const RenderScene& scene;
    RGBuilder&         builder;
    RGBlackboard&      blackboard; // the view's
};

// Before the picture is developed.
struct DevelopContext
{
    SceneView&            view;
    RGBuilder&            builder;
    const RGTextureHandle color;     // single sampled, not yet developed
    RGBindingSet          published; // bound over the develop pass's neutral images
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
