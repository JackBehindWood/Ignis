#pragma once

#include "Viewport/EditorSceneOverlay.h"
#include <Ignis/Rendering/Pipeline/SceneRenderer.h>
#include <Ignis/Rendering/Pipeline/SceneView.h>
#include <Ignis/Scene/SceneExtractor.h>

namespace Ignis
{

// One view of the scene: its camera, its targets and its snapshot of the scene.
struct EditorView
{
    SceneExtractor extractor;
    SceneView      view;
    CameraData     camera      = CameraData::identity();
    float          pixel_scale = 1.0f;
};

// Either may be null, which skips its pass.
struct OverlayMaterials
{
    Material* grid    = nullptr;
    Material* outline = nullptr;
};

// Records the scene and the editor overlays into the view's output. The extractor must have prepared the scene.
void render_editor_view(SceneRenderer& renderer, EditorSceneOverlay& overlay, EditorView& view, const Scene& scene,
                        Entity selected, const OverlayMaterials& materials, RGBuilder& builder);

} // namespace Ignis
