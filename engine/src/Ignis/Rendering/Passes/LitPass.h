#pragma once

#include "Ignis/Rendering/Passes/PassCommon.h"
#include "Ignis/Rendering/Passes/ShadowPass.h"
#include "Ignis/Rendering/RenderGraph/RGBindingSet.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Sky/Atmosphere.h"

namespace Ignis
{
class RGResources;

// What every pass that shades surfaces reads.
struct LightingHandles
{
    ShadowAtlases         shadows;
    AtmosphereHandles     atmosphere; // when the scene has one
    RGBufferHandle        clusters;   // the light lists, when the view uses them
    ScreenLightingHandles screen;
    RGBindingSet          shadow; // what the shadow module published
    RGTextureHandle       fog;    // the froxels, when there is fog
};

// Declares that the next pass reads them.
void read_lighting(RGBuilder& builder, const LightingHandles& lighting);
// The environment that lights the view's surfaces.
EnvironmentMaps scene_environment(SceneView& view, const RenderScene& rs, const LightingHandles& lighting);
void bind_screen_lighting(ShaderBinder& binder, const RGResources& resources, const ScreenLightingHandles& screen);
// Binds the frame data, environment, lights, shadows and screen space results.
void bind_lighting(ShaderBinder& binder, SceneView& view, const RGResources& resources, const LightingHandles& lighting,
                   const EnvironmentMaps& environment);

// What a pass needs to take the air and fog back out of the last lit frame.
struct MediaInputs
{
    SceneView*      view = nullptr;
    LightingHandles lighting;
    EnvironmentMaps environment;
};
// Declares that the next pass reads them.
MediaInputs read_media(RGBuilder& builder, SceneView& view, const RenderScene& rs, const LightingHandles& lighting);
void        bind_media(ShaderBinder& binder, const RGResources& resources, const MediaInputs& media);

// The forward lit batches from first on whose material passes the filter.
enum class LitBatches
{
    All,
    Opaque,
    Blended,
    WithoutGBuffer,
};
void draw_lit_batches(SceneView& view, const RGResources& resources, GRICommandList& cmd,
                      const LightingHandles& lighting, const EnvironmentMaps& environment, LitBatches which);

// The sky behind whatever has been drawn, decided while recording.
struct SkyDraw
{
    bool                       enabled = false;
    EnvironmentMaps            environment;
    SkyCamera                  camera;
    Optional<AtmosphereParams> air;
    AtmosphereHandles          atmosphere;
    GPUFog                     fog{}; // in the frame the camera looks up the maps in
    RGTextureHandle            fog_volume;
};
SkyDraw make_sky_draw(SceneView& view, const RenderScene& rs, const LightingHandles& lighting);
void    draw_scene_sky(const SkyDraw& sky, const RGResources& resources, GRICommandList& cmd);

} // namespace Ignis
