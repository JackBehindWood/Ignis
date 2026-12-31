#pragma once

#include "Ignis/Rendering/Core/PipelineEntry.h"
#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/RenderGraph/RGBindingSet.h"
#include "Ignis/Rendering/Lighting/Environment.h"

namespace Ignis
{

class RGBuilder;
class RGBlackboard;
class Material;
class SceneView;
struct RenderScene;
struct GPUFrameData;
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

// Asked of every module before anything about the view is produced.
struct ViewRequest
{
    SceneView&         view;
    const RenderScene& scene;
    ViewNeeds&         needs;
};

struct PrepareContext
{
    SceneView&         view;
    const RenderScene& scene;
    GPUFrameData&      frame; // uploaded after every module has prepared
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

// On the view's blackboard before the geometry: what the world light provider knows of the air, for who lights it.
struct AirLight
{
    RGBindingSet bindings;
};

// On the view's blackboard: a sky other than the scene's photograph, which then lights the surfaces.
struct SceneSky
{
    EnvironmentMaps environment;
    RGBindingSet    reads; // what a pass that lights from it, or draws it, reads
};

// What the provider of a role hands to whoever shades.
template <typename Role>
struct Published
{
    RGBindingSet bindings;
};

} // namespace Ignis
