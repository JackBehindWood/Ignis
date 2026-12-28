#pragma once
#include "UI/Panels/IPanel.h"
#include "UI/SceneEditor/SceneEditorContext.h"
#include <Ignis/Asset/Asset.h>

namespace Ignis
{
class GRITexture2D;

class MaterialEditorPanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{8, "Material Editor", PanelKind::Closeable};
    void                       update(float ts, IWorkspaceData* ctx) override;
    void                       draw(IWorkspaceData* ctx) override;

private:
    enum class SlotEdit : uint8_t
    {
        None,
        Assigned,
        Cleared,
    };

    static SlotEdit draw_pbr_texture_slot(const char* label, AssetID& asset, GRITexture2D* default_preview);

    MaterialTarget m_target;
};

} // namespace Ignis
