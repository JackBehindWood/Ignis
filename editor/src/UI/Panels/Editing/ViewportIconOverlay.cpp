#include "edpch.h"
#include "UI/Panels/Editing/ViewportIconOverlay.h"
#include "Assets/EditorResourceCache.h"
#include "Editing/ViewportLogic.h"
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/SceneRegistry.h>

namespace Ignis
{

namespace
{

GRITexture2D* texture_of(IconKind kind)
{
    EditorResourceCache& cache = EditorResourceCache::get();
    switch (kind)
    {
        case IconKind::Camera:
            return cache.get_camera_icon();
        case IconKind::Sky:
            return cache.get_sky_icon();
        case IconKind::Fog:
            return cache.get_fog_icon();
        case IconKind::AreaLight:
            return cache.get_area_light_icon();
        default:
            return cache.get_light_icon();
    }
}

} // namespace

void draw_scene_icons(const Vector<SceneIcon>& icons, Entity selected, const CameraData& camera, ImVec2 vp_min,
                      ImVec2 vp_size)
{
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    draw_list->PushClipRect(vp_min, {vp_min.x + vp_size.x, vp_min.y + vp_size.y}, true);
    constexpr float k_half = k_icon_size * 0.5f;
    const auto channel = [](float value) { return static_cast<int>(Math::min(Math::max(value, 0.0f), 1.0f) * 255); };
    for (const SceneIcon& icon : icons)
    {
        GRITexture2D* texture = texture_of(icon.kind);
        const auto    centre  = project_to_screen(camera.view_projection, icon.position, {vp_min.x, vp_min.y},
                                                  {vp_size.x, vp_size.y}, 0.0f);
        if (!texture || !centre)
        {
            continue;
        }
        if (icon.entity == selected)
        {
            draw_list->AddCircle({centre->x, centre->y}, k_half + 2.0f, IM_COL32(66, 150, 255, 255), 0, 2.0f);
        }
        draw_list->AddImage(reinterpret_cast<ImTextureID>(texture->get_native_handle()),
                            {centre->x - k_half, centre->y - k_half}, {centre->x + k_half, centre->y + k_half}, {0, 0},
                            {1, 1}, IM_COL32(channel(icon.tint.x), channel(icon.tint.y), channel(icon.tint.z), 255));
    }
    draw_list->PopClipRect();
}

// Range and shape of the selected light or camera, drawn over the scene.
void draw_entity_shapes(Entity entity, float arrow_length, float aspect, const CameraData& camera, ImVec2 vp_min,
                        ImVec2 vp_size)
{
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    draw_list->PushClipRect(vp_min, {vp_min.x + vp_size.x, vp_min.y + vp_size.y}, true);
    // A point light's circles read as a ball only when their far halves are fainter.
    const bool        ball   = entity.has_component<PointLightComponent>();
    const Math::Vec3f centre = entity.get_component<TransformComponent>().position;
    const float       depth  = (centre - camera.position).length();
    for (const ShapeSegment& segment : entity_shapes(entity, arrow_length, aspect))
    {
        const bool behind = ball && ((segment.a + segment.b) * 0.5f - camera.position).length() > depth;
        if (const auto line = project_segment(camera.view_projection, segment.a, segment.b, {vp_min.x, vp_min.y},
                                              {vp_size.x, vp_size.y}))
        {
            draw_list->AddLine({line->first.x, line->first.y}, {line->second.x, line->second.y},
                               segment.inner || behind ? IM_COL32(255, 210, 90, 80) : IM_COL32(255, 210, 90, 230),
                               segment.inner || behind ? 1.0f : 1.8f);
        }
    }
    draw_list->PopClipRect();
}

void draw_light_handles(const Scene& scene, Entity entity, const Vector<LightHandle>& handles,
                        const Optional<LightHandle>& hot, const CameraData& camera, ImVec2 vp_min, ImVec2 vp_size)
{
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    draw_list->PushClipRect(vp_min, {vp_min.x + vp_size.x, vp_min.y + vp_size.y}, true);
    for (const LightHandle& handle : handles)
    {
        const auto point = project_to_screen(camera.view_projection, handle.position, {vp_min.x, vp_min.y},
                                             {vp_size.x, vp_size.y}, 0.01f);
        if (!point)
        {
            continue;
        }
        const bool is_hot = hot && hot->kind == handle.kind && hot->side == handle.side;
        // Inner cone handles are hollow and smaller, so they read apart from the outer ones.
        const bool  inner  = handle.kind == LightHandleKind::SpotInner;
        const float radius = (inner ? 4.0f : 5.5f) + (is_hot ? 2.0f : 0.0f);
        const ImU32 fill   = is_hot  ? IM_COL32(255, 255, 255, 255)
                             : inner ? IM_COL32(40, 30, 0, 200)
                                     : IM_COL32(255, 210, 90, 255);
        draw_list->AddCircleFilled({point->x, point->y}, radius, fill);
        draw_list->AddCircle({point->x, point->y}, radius,
                             inner ? IM_COL32(255, 210, 90, 255) : IM_COL32(40, 30, 0, 255), 0, 1.5f);
    }
    if (hot)
    {
        const String text  = handle_label(scene, entity, *hot);
        const ImVec2 mouse = ImGui::GetIO().MousePos;
        const ImVec2 at    = {mouse.x + 16.0f, mouse.y - 8.0f};
        const ImVec2 size  = ImGui::CalcTextSize(text.c_str());
        draw_list->AddRectFilled({at.x - 6.0f, at.y - 3.0f}, {at.x + size.x + 6.0f, at.y + size.y + 3.0f},
                                 IM_COL32(20, 20, 20, 220), 4.0f);
        draw_list->AddText(at, IM_COL32(255, 255, 255, 255), text.c_str());
    }
    draw_list->PopClipRect();
}

} // namespace Ignis
