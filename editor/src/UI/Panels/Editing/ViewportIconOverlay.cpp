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
    for (const ShapeSegment& segment : entity_shapes(entity, arrow_length, aspect))
    {
        if (const auto line = project_segment(camera.view_projection, segment.a, segment.b, {vp_min.x, vp_min.y},
                                              {vp_size.x, vp_size.y}))
        {
            draw_list->AddLine({line->first.x, line->first.y}, {line->second.x, line->second.y},
                               segment.inner ? IM_COL32(255, 210, 90, 110) : IM_COL32(255, 210, 90, 220), 1.5f);
        }
    }
    draw_list->PopClipRect();
}

void draw_light_handles(const Vector<LightHandle>& handles, const Optional<LightHandle>& hot, const CameraData& camera,
                        ImVec2 vp_min, ImVec2 vp_size)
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
        draw_list->AddCircleFilled({point->x, point->y}, is_hot ? 6.0f : 4.5f,
                                   is_hot ? IM_COL32(255, 255, 255, 255) : IM_COL32(255, 210, 90, 255));
        draw_list->AddCircle({point->x, point->y}, is_hot ? 6.0f : 4.5f, IM_COL32(40, 30, 0, 255));
    }
    draw_list->PopClipRect();
}

} // namespace Ignis
