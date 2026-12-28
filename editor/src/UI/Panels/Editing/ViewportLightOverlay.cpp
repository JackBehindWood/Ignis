#include "edpch.h"
#include "UI/Panels/Editing/ViewportLightOverlay.h"
#include "Assets/EditorResourceCache.h"
#include "Editing/ViewportLogic.h"
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Scene/SceneRegistry.h>

namespace Ignis
{

namespace
{

template <typename Light>
void draw_icons(Scene& scene, const CameraData& camera, ImVec2 vp_min, ImVec2 vp_size)
{
    GRITexture2D* icon = EditorResourceCache::get().get_light_icon();
    if (!icon)
    {
        return;
    }
    constexpr float k_half = 16.0f;

    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    draw_list->PushClipRect(vp_min, {vp_min.x + vp_size.x, vp_min.y + vp_size.y}, true);
    for (auto [entity, transform, light] : scene.registry().view<TransformComponent, Light>().each())
    {
        const auto centre = project_to_screen(camera.view_projection, transform.position, {vp_min.x, vp_min.y},
                                              {vp_size.x, vp_size.y}, 0.0f);
        if (!centre)
        {
            continue;
        }
        const auto channel = [](float value)
        { return static_cast<int>(Math::min(Math::max(value, 0.0f), 1.0f) * 255); };
        draw_list->AddImage(reinterpret_cast<ImTextureID>(icon->get_native_handle()),
                            {centre->x - k_half, centre->y - k_half}, {centre->x + k_half, centre->y + k_half}, {0, 0},
                            {1, 1},
                            IM_COL32(channel(light.color.x), channel(light.color.y), channel(light.color.z), 255));
    }
    draw_list->PopClipRect();
}

} // namespace

void draw_light_icons(Scene& scene, const CameraData& camera, ImVec2 vp_min, ImVec2 vp_size)
{
    draw_icons<DirectionalLightComponent>(scene, camera, vp_min, vp_size);
    draw_icons<PointLightComponent>(scene, camera, vp_min, vp_size);
    draw_icons<SpotLightComponent>(scene, camera, vp_min, vp_size);
}

// Range and shape of the selected light, drawn over the scene.
void draw_light_shapes(Entity entity, float arrow_length, const CameraData& camera, ImVec2 vp_min, ImVec2 vp_size)
{
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    draw_list->PushClipRect(vp_min, {vp_min.x + vp_size.x, vp_min.y + vp_size.y}, true);

    const auto screen = [&](const Math::Vec3f& point)
    { return project_to_screen(camera.view_projection, point, {vp_min.x, vp_min.y}, {vp_size.x, vp_size.y}, 0.01f); };
    for (const LightSegment& segment : light_shapes(entity, arrow_length))
    {
        const auto a = screen(segment.a);
        const auto b = screen(segment.b);
        if (a && b)
        {
            draw_list->AddLine({a->x, a->y}, {b->x, b->y},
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
