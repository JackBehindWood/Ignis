#pragma once

#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGResource.h"

namespace Ignis
{

// What the screen space effects found, for the lit passes; invalid when they did not run.
struct ScreenLightingHandles
{
    RGTextureHandle indirect; // bounced light, visibility
    RGTextureHandle bent;     // bent normal
    RGTextureHandle view_depth;
    RGTextureHandle specular; // reflected light by how sure it is, and how sure
    RGTextureHandle meta;     // what the denoiser keeps of a traced pixel, for its debug view
};
class ShaderBinder;
class GRICommandList;
class RGBuilder;

// The graph handles of the buffers every geometry pass draws from; invalid when there is nothing to draw.
struct DrawHandles
{
    RGBufferHandle indices;
    RGBufferHandle args;
};

// The frame data the scene is drawn with, jitter and all.
void bind_view_frame(const ViewState& state, ShaderBinder& binder);
void bind_instances(ViewState& state, ShaderBinder& binder);
// Sets the batcher's vertex and index buffers; false when no geometry has been uploaded.
bool bind_scene_geometry(GRICommandList& cmd);
// Declares that the next pass reads them.
void read_draws(RGBuilder& builder, const DrawHandles& draws);

} // namespace Ignis
