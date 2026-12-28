#include <Ignis.h>
#include "Editing/EditorView.h"

#include <Ignis/Rendering/RenderGraph/RGBuilder.h>

namespace Ignis
{

void render_editor_view(SceneRenderer& renderer, EditorSceneOverlay& overlay, EditorView& view, const Scene& scene,
                        Entity selected, const OverlayMaterials& materials, RGBuilder& builder)
{
    const RenderScene&       rs      = view.extractor.extract(scene, view.camera);
    const SceneRenderHandles handles = renderer.render_scene(view.view, rs, builder);
    // Overlays draw after the post chain, so their colours reach the screen unchanged.
    const SceneRenderHandles shown = renderer.render_post(view.view, handles, builder);
    const RGTextureHandle    color = shown.color;
    RGTextureHandle          depth = shown.depth;
    if (view.game_view || view.clean)
    {
        return;
    }
    const RGTextureHandle still = renderer.render_overlay_depth(view.view, handles, builder);
    if (still.is_valid())
    {
        depth = still;
    }
    if (view.show_grid)
    {
        overlay.draw_grid(view.view, color, depth, materials.grid, builder);
    }

    const RGTextureHandle mask = overlay.draw_selection_mask(view.view, selected, depth, builder);
    overlay.draw_outline_composite(color, mask, materials.outline, view.pixel_scale, builder);
}

} // namespace Ignis
