#pragma once

#include "RenderScene.h"
#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/Shadows/Shadows.h"
#include "Ignis/Rendering/Core/FrameUniformAllocator.h"
#include "Ignis/Rendering/GRI/GRICommandList.h"
#include "Ignis/Rendering/GRI/GRIDefinitions.h"
#include "Ignis/Rendering/Resources/Material.h"
#include "Ignis/Rendering/RenderGraph/RGResource.h"

namespace Ignis
{
class ShaderBinder;
class RGBuilder;

struct SceneRenderHandles
{
    RGTextureHandle color;
    RGTextureHandle depth;
};

// Records the passes that draw a view. Holds no state of its own.
class SceneRenderer
{
public:
    SceneRenderHandles render_scene(SceneView&, const RenderScene&, RGBuilder&);
    // Resolves and develops the scene; returns the display image and the single-sample depth for overlays.
    SceneRenderHandles render_tonemap(SceneView&, const SceneRenderHandles& scene, RGBuilder&);

private:
    void build_commands(SceneView&, const RenderScene&);
    void ensure_gpu_buffers(SceneView&);
    void build_shadow_commands(SceneView&, const RenderScene&, Vector<uint32_t>& visible_indices);
    void bind_instances(SceneView&, ShaderBinder&);
    void add_shadow_pass(SceneView&, RGBuilder&, RGTextureHandle atlas, bool cascade, RGBufferHandle indices,
                         RGBufferHandle args);
};

} // namespace Ignis
