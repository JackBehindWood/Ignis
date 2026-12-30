#include "edpch.h"
#include "UI/Panels/Assets/MaterialPreviewPanel.h"
#include "Assets/EditorPrimitives.h"
#include "UI/ImExt/Widgets.h"
#include <Ignis/Rendering/Core/RenderSystem.h>
#include <Ignis/Settings/EngineSettingsManager.h>

namespace Ignis
{

namespace
{

AssetID primitive_mesh(PrimShape shape)
{
    return AssetID{EditorPrimitives::prim_mesh_key(static_cast<int>(shape))};
}

} // namespace

MaterialPreviewPanel::MaterialPreviewPanel(SceneEditorContext& context)
    : m_context(context),
      m_preview({AssetID{EditorPrimitives::k_preview_sphere_key}, primitive_mesh(PrimShape::Cube),
                 primitive_mesh(PrimShape::Quad)})
{
}

bool MaterialPreviewPanel::follow_target()
{
    const MaterialTarget& target = m_context.material_editor_target;
    if (target.asset)
    {
        MaterialComponent material;
        material.material_id = target.asset;
        m_preview.set_material(material);
        return true;
    }
    const Entity entity = m_context.scene && target.entity ? m_context.scene->find_entity(target.entity) : Entity{};
    if (!entity.is_valid() || !entity.has_component<MaterialComponent>())
    {
        return false;
    }
    m_preview.set_material(entity.get_component<MaterialComponent>());
    return true;
}

void MaterialPreviewPanel::update(float ts)
{
    m_has_material    = follow_target();
    m_view.delta_time = ts;
    m_extractor.prepare(m_preview.scene());
}

void MaterialPreviewPanel::draw()
{
    const auto choice = [](const char* label, bool active)
    {
        const bool pressed = ImExt::Pill(label, active);
        ImGui::SameLine();
        return pressed;
    };
    constexpr const char* k_shapes[] = {"Sphere", "Cube", "Plane"};
    constexpr const char* k_lights[] = {"Day", "Sunset", "Night"};
    for (uint32_t i = 0; i < 3; ++i)
    {
        if (choice(k_shapes[i], m_preview.shape() == static_cast<PreviewShape>(i)))
        {
            m_preview.set_shape(static_cast<PreviewShape>(i));
        }
    }
    ImGui::Dummy({12.0f, 0.0f});
    ImGui::SameLine();
    for (uint32_t i = 0; i < 3; ++i)
    {
        if (choice(k_lights[i], m_preview.light() == static_cast<PreviewLight>(i)))
        {
            m_preview.set_light(static_cast<PreviewLight>(i));
        }
    }
    float bias = m_preview.exposure_bias();
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x, 160.0f));
    if (ImExt::SliderFloat("##exposure", &bias, -4.0f, 4.0f, "Exposure %+.1f"))
    {
        m_preview.set_exposure_bias(bias);
    }

    const ImVec2       avail = ImGui::GetContentRegionAvail();
    const ImVec2       scale = ImGui::GetIO().DisplayFramebufferScale;
    const RenderExtent want  = to_pixel_extent(avail.x, avail.y, scale.x, scale.y);
    if (want.width > 0 && want.height > 0)
    {
        m_pending = want;
    }
    if (!m_has_material)
    {
        ImExt::EmptyState("No material selected", "Pick one in the list");
        return;
    }
    GRITexture2D* output = m_view.get_output();
    if (!output)
    {
        return;
    }
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Image(reinterpret_cast<ImTextureID>(output->get_native_handle()), avail);
    ImGui::SetCursorScreenPos(at);
    ImGui::InvisibleButton("##orbit", avail);
    if (ImGui::IsItemActive())
    {
        const ImVec2 drag = ImGui::GetIO().MouseDelta;
        m_preview.orbit(-drag.x * 0.008f, drag.y * 0.008f);
    }
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0.0f)
    {
        m_preview.zoom(std::pow(0.9f, ImGui::GetIO().MouseWheel));
    }
}

void MaterialPreviewPanel::flush_resize()
{
    m_extent = m_pending;
    m_view.resize(m_extent.width, m_extent.height);
}

void MaterialPreviewPanel::render()
{
    if (!m_has_material || !m_extent.width || !m_extent.height)
    {
        return;
    }
    const RenderSettings& rendering = EngineSettingsManager::get().settings().rendering;
    m_view.temporal_aa              = rendering.temporal_aa;
    m_view.smaa                     = rendering.smaa;
    m_view.sharpness                = rendering.sharpness;
    m_view.dither                   = true;

    const CameraData camera =
        m_preview.camera(static_cast<float>(m_extent.width) / static_cast<float>(m_extent.height));
    m_renderer.render_post(
        m_view, m_renderer.render_scene(m_view, m_extractor.extract(m_preview.scene(), camera), m_builder), m_builder);
    m_builder.execute(RenderSystem::get_command_list());
}

} // namespace Ignis
