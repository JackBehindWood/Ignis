#pragma once

#include <Ignis/Rendering/GRI/GRIDefinitions.h>
#include <Ignis/Rendering/GRI/GRIResource.h>
#include <Ignis/Rendering/Resources/Material.h>
#include <Ignis/Rendering/RenderGraph/RGResource.h>
#include <Ignis/Scene/Entity.h>

namespace Ignis
{
class RGBuilder;
class SceneView;

class EditorSceneOverlay
{
public:
    void            resize(uint32_t w, uint32_t h, float pixel_scale = 1.0f);
    void            draw_grid(const SceneView& view, RGTextureHandle color, RGTextureHandle depth, RGBuilder& builder);
    RGTextureHandle draw_selection_mask(const SceneView& view, Entity selected, RGTextureHandle depth,
                                        RGBuilder& builder);
    void            draw_outline_composite(RGTextureHandle color, RGTextureHandle mask_rt, RGBuilder& builder);

    GRITexture2D* get_sel_mask_rt() const
    {
        return m_sel_mask_rt.get();
    }

private:
    struct SelectionShaders
    {
        SharedPtr<RenderShader> vs;
        SharedPtr<RenderShader> ps;
    };

    SharedPtr<Material> selection_material(bool masked, GRICullMode cull);

    GRITexture2DPtr  m_sel_mask_rt;
    SelectionShaders m_sel_shaders[2]; // opaque, masked
    uint32_t         m_width       = 0;
    uint32_t         m_height      = 0;
    float            m_pixel_scale = 1.0f;
};

} // namespace Ignis
