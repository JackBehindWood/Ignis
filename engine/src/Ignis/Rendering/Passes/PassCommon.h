#pragma once

#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGResource.h"

namespace Ignis
{

class ShaderBinder;
class GRICommandList;
class RGBuilder;
class RGBindingSet;
class RGResources;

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
// Binds what was published: textures, and constants written this frame.
void bind_set(ShaderBinder& binder, const RGResources& resources, const RGBindingSet& set);
// Declares that the next pass reads them.
void read_draws(RGBuilder& builder, const DrawHandles& draws);

} // namespace Ignis
