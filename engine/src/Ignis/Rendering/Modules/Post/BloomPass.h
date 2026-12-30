#pragma once

#include "Ignis/Rendering/Pipeline/SceneView.h"
#include "Ignis/Rendering/RenderGraph/RGResource.h"

namespace Ignis
{

class Material;
class RGBuilder;

// Down the chain, and back up it.
using BloomMaterials = Array<SharedPtr<Material>, 2>;

// The spread light of the scene's image at half its size, or nothing for an image too small to halve.
RGTextureHandle add_bloom_passes(SceneView& view, RGBuilder& builder, RGTextureHandle color,
                                 const BloomMaterials& materials, float scatter);

} // namespace Ignis
