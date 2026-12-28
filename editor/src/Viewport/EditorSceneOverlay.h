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

// Mirrors outline_composite.hlsl.
struct OutlineParams
{
    float color[4];
    float width; // in pixels
    float padding[3];
};

class EditorSceneOverlay
{
public:
    void            draw_grid(const SceneView& view, RGTextureHandle color, RGTextureHandle depth, Material* material,
                              RGBuilder& builder);
    RGTextureHandle draw_selection_mask(const SceneView& view, Entity selected, RGTextureHandle depth,
                                        RGBuilder& builder);
    void draw_outline_composite(RGTextureHandle color, RGTextureHandle mask_rt, Material* material, float pixel_scale,
                                RGBuilder& builder);

private:
    struct SelectionShaders
    {
        SharedPtr<RenderShader> vs;
        SharedPtr<RenderShader> ps;
    };

    SharedPtr<Material> selection_material(bool masked, GRICullMode cull);

    SelectionShaders m_sel_shaders[2]; // opaque, masked
};

} // namespace Ignis
