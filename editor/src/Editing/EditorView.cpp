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
    // Overlays draw after the tonemap, so their colours reach the screen unchanged.
    const auto [color, depth] = renderer.render_tonemap(view.view, handles, builder);
    if (view.game_view)
    {
        return;
    }
    overlay.draw_grid(view.view, color, depth, materials.grid, builder);

    const RGTextureHandle mask = overlay.draw_selection_mask(view.view, selected, depth, builder);
    overlay.draw_outline_composite(color, mask, materials.outline, view.pixel_scale, builder);
}

} // namespace Ignis
