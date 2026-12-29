#pragma once

#include "UI/Workspace/IPanel.h"
#include "Editing/MaterialPreview.h"
#include "Editing/SceneEditorContext.h"
#include <Ignis/Rendering/Pipeline/SceneRenderer.h>
#include <Ignis/Rendering/RenderGraph/RGBuilder.h>
#include <Ignis/Scene/SceneExtractor.h>
#include <Ignis/UI/RenderExtent.h>

namespace Ignis
{

class MaterialPreviewPanel : public IPanel
{
public:
    static constexpr PanelInfo k_info{14, "Preview", PanelKind::Docked};

    explicit MaterialPreviewPanel(SceneEditorContext& context);

    void update(float ts) override;
    void draw() override;
    void render() override;

    bool has_pending_resize() const override
    {
        return m_pending != m_extent;
    }
    void flush_resize() override;

private:
    // The target's material, as the preview's shape wears it. False when there is none.
    bool follow_target();

    SceneEditorContext& m_context;
    MaterialPreview     m_preview;
    SceneExtractor      m_extractor;
    SceneRenderer       m_renderer;
    SceneView           m_view;
    RGBuilder           m_builder;
    RenderExtent        m_extent;
    RenderExtent        m_pending;
    bool                m_has_material = false;
};

} // namespace Ignis
