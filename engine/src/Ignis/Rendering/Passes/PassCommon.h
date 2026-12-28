#pragma once

#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGResource.h"

namespace Ignis
{
class ShaderBinder;
class GRICommandList;
class RGBuilder;

// The graph handles of the buffers every geometry pass draws from; invalid when there is nothing to draw.
struct DrawHandles
{
    RGBufferHandle indices;
    RGBufferHandle args;
};

void bind_instances(ViewState& state, ShaderBinder& binder);
// Sets the batcher's vertex and index buffers; false when no geometry has been uploaded.
bool bind_scene_geometry(GRICommandList& cmd);
// Declares that the next pass reads them.
void read_draws(RGBuilder& builder, const DrawHandles& draws);

} // namespace Ignis
