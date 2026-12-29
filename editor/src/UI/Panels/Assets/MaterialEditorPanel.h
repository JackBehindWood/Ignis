#pragma once
#include "UI/Workspace/IPanel.h"
#include "Editing/SceneEditorContext.h"
#include "Editing/ComponentEdits.h"
#include <Ignis/Asset/Asset.h>

namespace Ignis
{
class GRITexture2D;

class MaterialEditorPanel : public IPanel
{
public:
    explicit MaterialEditorPanel(SceneEditorContext& context)
        : m_context(context)
    {
    }

    static constexpr PanelInfo k_info{k_material_editor_panel, "Material", PanelKind::Docked};
    void                       update(float ts) override;
    void                       draw() override;

private:
    SceneEditorContext& m_context;
    enum class SlotEdit : uint8_t
    {
        None,
        Assigned,
        Cleared,
    };

    static SlotEdit draw_pbr_texture_slot(const char* label, AssetID& asset, GRITexture2D* default_preview);

    MaterialTarget m_target;
    // Undo for a material an entity carries itself.
    ComponentEdits m_edits;
    // .mat files changed since they were last written.
    UnorderedMap<uint64_t, bool> m_unsaved;
};

} // namespace Ignis
