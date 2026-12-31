#pragma once

#include "Ignis/Rendering/GRI/GRIDefinitions.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"
#include "Ignis/Rendering/Materials/Material.h"

namespace Ignis
{

class SceneView;

// SMAA 1x: a display-like copy, its edges, the blend weights and the blend.
struct SmaaPipelines
{
    Array<SharedPtr<Material>, 4> passes;
    GRITexture2DPtr               area;
    GRITexture2DPtr               search;
};

void create_smaa_tables(SmaaPipelines& pipelines);

RGTextureHandle add_smaa(SceneView& view, float exposure, RGBuilder& builder, RGTextureHandle color,
                         const SmaaPipelines& pipelines);

} // namespace Ignis
