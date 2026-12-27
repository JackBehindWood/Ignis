#pragma once
#include "IPanel.h"
#include "UI/SceneEditor/SceneEditorContext.h"
#include <Ignis/Asset/Asset.h>

namespace Ignis
{
class GRITexture2D;

class MaterialEditorPanel : public IPanel
{
public:
    PanelId     get_id() const override;
    const char* get_title() const override
    {
        return "Material Editor";
    }
    void update(float ts, IWorkspaceData* ctx) override;
    void draw(IWorkspaceData* ctx) override;
    bool is_closeable() const override
    {
        return true;
    }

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
