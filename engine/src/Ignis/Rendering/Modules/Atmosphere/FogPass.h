#pragma once

#include "Ignis/Rendering/Modules/Atmosphere/Fog.h"
#include "Ignis/Rendering/Passes/LitPass.h"
#include "Ignis/Rendering/RenderGraph/RGHistory.h"

namespace Ignis
{

struct FogPipelines
{
    SharedPtr<ComputePipelineEntry> inject;
    SharedPtr<ComputePipelineEntry> integrate;
    SharedPtr<Material>             sky; // a photographed sky seen through it
};

// A view's air constants this frame, and the froxels it keeps.
struct FogState
{
    AirConstants     air;
    RGHistoryTexture history;
    float            history_pre_exposure = 1.0f;
    float            history_reach        = 0.0f;
};

// Zero for an orthographic camera, whose rays do not spread from a point.
GPUFog fog_constants(const RenderScene& rs, const ViewState& state, VolumetricQuality quality);

// Lights the fog in froxels over the view and sums them along each ray. Needs the view's air constants.
RGTextureHandle add_fog_passes(SceneView& view, const RenderScene& rs, RGBuilder& builder,
                               const LightingHandles& lighting, const FogPipelines& pipelines, FogState& fog);

void draw_fogged_sky(GRICommandList& cmd, const FogPipelines& pipelines, const SkyDraw& sky, const GPUFog& fog,
                     GRITexture2D* froxels);

} // namespace Ignis
