#include "edpch.h"
#include "ViewportPanel.h"
#include <Ignis/Reflection/Engine.gen.h>
#include "Commands/SceneCommands.h"
#include "Editing/ViewportLogic.h"

#include "Editing/SceneEditorContext.h"
#include "UI/ImExt/ImExt.h"
#include "Assets/EditorResourceCache.h"
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Rendering/Core/Renderer.h>
#include <Ignis/Rendering/Resources/RenderMesh.h>
#include <Ignis/Core/Application.h>

namespace Ignis
{

namespace
{

} // namespace

namespace Utils
{

static void draw_toolbar_overlay(SceneEditorContext* data)
{
    auto& cache = EditorResourceCache::get();

    constexpr float k_padding   = 10.0f;
    constexpr float k_img_size  = 24.0f;
    constexpr float k_frame_pad = 2.0f;
    constexpr float k_btn_size  = k_img_size + 2.0f * k_frame_pad; // total button footprint: 28px
    constexpr float k_spacing   = 4.0f;

    const ImVec4 k_accent = {0.38f, 0.52f, 0.67f, 1.00f};

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {k_spacing, 0.0f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {k_frame_pad, k_frame_pad});

    ImGui::PushStyleColor(ImGuiCol_Button, {0.08f, 0.08f, 0.08f, 0.72f});
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {0.22f, 0.22f, 0.22f, 0.88f});
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, {0.30f, 0.30f, 0.30f, 1.00f});

    const float window_width    = ImGui::GetWindowWidth();
    const float total_toolbar_w = 2.0f * k_btn_size + k_spacing;
    const float start_x         = (window_width - total_toolbar_w) * 0.5f;
    ImGui::SetCursorPos({start_x, k_padding});

    auto image_btn = [&](const char* id, GRITexture2D* icon, bool accent) -> bool
    {
        if (accent)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, k_accent);
        }
        bool clicked = false;
        if (icon)
        {
            ImTextureID tex_id = reinterpret_cast<ImTextureID>(icon->get_native_handle());
            clicked            = ImGui::ImageButton(id, tex_id, {k_img_size, k_img_size});
        }
        else
        {
            clicked = ImGui::Button(id, {k_btn_size, k_btn_size});
        }
        if (accent)
        {
            ImGui::PopStyleColor();
        }
        return clicked;
    };

    SimulationState sim   = data->sim_state;
    GizmoMode&      gizmo = data->gizmo;

    auto draw_gizmo_btn = [&]()
    {
        if (image_btn("##gizmo", cache.get_gizmo_icon(), false))
        {
            gizmo = static_cast<GizmoMode>((static_cast<uint8_t>(gizmo) + 1) % 3);
        }

        // Badge: single char at bottom-right corner of the button
        {
            const char* badge   = (gizmo == GizmoMode::Translate) ? "T" : (gizmo == GizmoMode::Rotate) ? "R" : "S";
            ImVec2      bmax    = ImGui::GetItemRectMax();
            ImVec2      txt_pos = {bmax.x - 9.0f, bmax.y - 12.0f};
            ImGui::GetWindowDrawList()->AddText(txt_pos, IM_COL32(255, 255, 255, 220), badge);
        }

        if (ImGui::IsItemHovered())
        {
            const char* tip = (gizmo == GizmoMode::Translate) ? "Gizmo Mode: Translate (T)"
                              : (gizmo == GizmoMode::Rotate)  ? "Gizmo Mode: Rotate (R)"
                                                              : "Gizmo Mode: Scale (S)";
            ImGui::SetTooltip("%s", tip);
        }
    };

    if (sim == SimulationState::Stopped)
    {
        if (image_btn("##play", cache.get_play_icon(), false))
        {
            data->sim_state = SimulationState::Playing;
        }
        ImGui::SameLine();
        draw_gizmo_btn();
    }
    else if (sim == SimulationState::Playing)
    {
        if (image_btn("##pause", cache.get_pause_icon(), false))
        {
            data->sim_state = SimulationState::Paused;
        }
        ImGui::SameLine();
        if (image_btn("##stop", cache.get_stop_icon(), false))
        {
            data->sim_state = SimulationState::Stopped;
        }
    }
    else // Paused
    {
        if (image_btn("##play", cache.get_play_icon(), false))
        {
            data->sim_state = SimulationState::Playing;
        }
        ImGui::SameLine();
        if (image_btn("##stop", cache.get_stop_icon(), false))
        {
            data->sim_state = SimulationState::Stopped;
        }
    }

    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(3);
}

} // namespace Utils

ViewportPanel::ViewportPanel(SceneEditorContext& context)
    : m_context(context)
{
    m_fly_camera.focus_on({0.0f, 0.0f, 0.0f}, {0.0f, 4.0f, -12.0f});
    m_fly_camera.set_perspective(60.0f, 0.1f, 1000.0f);
}

ImGuiWindowFlags ViewportPanel::get_window_flags() const
{
    return ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
}

template <typename Light>
static void draw_light_icons(Scene& scene, const CameraData& camera, ImVec2 vp_min, ImVec2 vp_size)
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

// Range and shape of the selected light, drawn over the scene.
static void draw_light_shapes(Entity entity, const CameraData& camera, ImVec2 vp_min, ImVec2 vp_size)
{
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    draw_list->PushClipRect(vp_min, {vp_min.x + vp_size.x, vp_min.y + vp_size.y}, true);

    const auto screen = [&](const Math::Vec3f& point)
    { return project_to_screen(camera.view_projection, point, {vp_min.x, vp_min.y}, {vp_size.x, vp_size.y}, 0.01f); };
    for (const LightSegment& segment : light_shapes(entity))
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

void ViewportPanel::push_window_style()
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
}

void ViewportPanel::pop_window_style()
{
    ImGui::PopStyleVar();
}

void ViewportPanel::update(float ts)
{
    ImGuiIO&            io   = ImGui::GetIO();
    SceneEditorContext* data = &m_context;

    // Snap: start new animation from an orient widget click
    if (m_orient_clicked >= 0)
    {
        m_snap.start(m_orient_clicked, m_fly_camera.get_yaw(), m_fly_camera.get_pitch());
        m_orient_clicked = -1;
    }

    // RMB cancels active snap
    if (m_hovered && io.MouseClicked[1])
    {
        m_snap.cancel();
        m_fly_camera.on_mouse_button(Mouse::ButtonRight, true);
    }
    if (io.MouseReleased[1])
    {
        m_fly_camera.on_mouse_button(Mouse::ButtonRight, false);
    }
    const float scroll = InputSystem::get_scroll_delta();
    if (m_hovered && scroll != 0.0f)
    {
        m_fly_camera.on_mouse_scroll(scroll);
    }

    m_fly_camera.on_mouse_move(io.MousePos.x, io.MousePos.y);

    const bool pressing_gizmo_shortcut =
        io.KeyShift && (ImGui::IsKeyDown(ImGuiKey_T) || ImGui::IsKeyDown(ImGuiKey_R) || ImGui::IsKeyDown(ImGuiKey_S));
    if (!pressing_gizmo_shortcut)
    {
        m_fly_camera.update(ts);
    }

    // TODO: we should probably create an Editor Animation System, for things like this!
    if (const auto angles = m_snap.tick(ts))
    {
        m_fly_camera.set_orientation(angles->x, angles->y);
    }

    if (data)
    {
        if (data->focus_request)
        {
            const CameraData& cd   = m_fly_camera.get_camera_data();
            const Math::Vec3f diff = *data->focus_request - cd.position;
            float             dist = Math::max(diff.length(), 3.0f);
            m_fly_camera.focus_on(*data->focus_request, dist);
            data->focus_request.reset();
        }

        data->viewport.camera = m_fly_camera.get_camera_data();
    }
}

void ViewportPanel::draw()
{
    SceneEditorContext* data = &m_context;

    const ImVec2       avail = ImGui::GetContentRegionAvail();
    const ImVec2       scale = ImGui::GetIO().DisplayFramebufferScale;
    const RenderExtent want  = to_pixel_extent(avail.x, avail.y, scale.x, scale.y);

    if (want.width > 0 && want.height > 0 && (want != m_extent || scale.x != m_pixel_scale))
    {
        m_pending_extent      = want;
        m_pending_pixel_scale = scale.x;
        m_resize_pending      = true;
    }
    const ImVec2 image_size = m_extent.width ? ImVec2{static_cast<float>(m_extent.width) / scale.x,
                                                      static_cast<float>(m_extent.height) / scale.y}
                                             : avail;

    GRITexture2D* color_rt = data->viewport.view.get_output();
    if (color_rt)
    {
        ImTextureID tex_id = reinterpret_cast<ImTextureID>(color_rt->get_native_handle());
        ImGui::Image(tex_id, image_size);
    }

    if (auto target = ImExt::DragDrop::Target<AssetDragPayload>())
    {
        if (const auto* hover = target.peek())
        {
            const char* hint   = viewport_drop_hint(*hover, data->kinds);
            const bool  compat = hint != nullptr;
            ImVec2      rmin   = ImGui::GetItemRectMin();
            ImVec2      rmax   = ImGui::GetItemRectMax();
            ImU32       tint   = compat ? IM_COL32(100, 200, 100, 30) : IM_COL32(200, 80, 80, 30);
            ImGui::GetWindowDrawList()->AddRectFilled(rmin, rmax, tint);
            target.draw_compat_feedback(compat, rmin, rmax, 0.f);
            if (hint)
            {
                ImGui::SetTooltip("%s", hint);
            }
        }
        if (const AssetDragPayload* p = target.accept())
        {
            auto& pm = ProjectManager::get();
            if (pm.is_open())
            {
                for (uint32_t i = 0; i < p->count; ++i)
                {
                    const auto& item = p->items[i];
                    if (const auto& drop = data->kinds.of(item.kind).drop_on_viewport)
                    {
                        drop(pm.descriptor().root / pm.descriptor().asset_source_dir / item.rel_path);
                    }
                }
            }
        }
    }

    m_hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup);
    data->shortcuts.set_active(ActionScope::Viewport, m_hovered);

    // Viewport bounds — valid after ImGui::Image above
    const ImVec2      vp_min = ImGui::GetItemRectMin();
    const ImVec2      vp_sz  = image_size;
    const CameraData& cd     = data->viewport.camera;

    bool gizmo_intercepted = false;

    if (data->scene)
    {
        draw_light_icons<DirectionalLightComponent>(*data->scene, cd, vp_min, vp_sz);
        draw_light_icons<PointLightComponent>(*data->scene, cd, vp_min, vp_sz);
        draw_light_icons<SpotLightComponent>(*data->scene, cd, vp_min, vp_sz);
    }

    if (data->selected_entity.is_valid() && data->selected_entity.has_component<TransformComponent>())
    {
        draw_light_shapes(data->selected_entity, cd, vp_min, vp_sz);

        ImExt::GizmoCtx gctx;
        gctx.vp_min    = vp_min;
        gctx.vp_size   = vp_sz;
        gctx.view_proj = cd.view_projection;
        gctx.view      = cd.view;
        gctx.proj      = cd.projection;
        gctx.cam_pos   = cd.position;

        const Reflect::TypeInfo& transform_type = Reflect::TypeOf<TransformComponent>::get();
        if (!m_gizmo_was_active)
        {
            m_gizmo_before = snapshot_component(data->selected_entity, transform_type);
        }

        TransformComponent& tc = data->selected_entity.get_component<TransformComponent>();
        Math::Transformf    xf{tc.position, tc.rotation, tc.scale};

        if (ImExt::ManipulateTransform(xf, data->gizmo, gctx))
        {
            tc.position = xf.position;
            tc.rotation = xf.rotation;
            tc.scale    = xf.scale;
        }

        const bool gizmo_active = ImExt::IsGizmoActive();

        if (!gizmo_active && m_gizmo_was_active)
        {
            commit_component(data->dispatcher, *data->scene, data->selected_entity, transform_type, m_gizmo_before);
        }

        m_gizmo_was_active = gizmo_active;
        gizmo_intercepted  = gizmo_active;
    }

    Utils::draw_toolbar_overlay(data);

    const ImVec2 orient_center{vp_min.x + vp_sz.x - 70.0f, vp_min.y + 70.0f};
    m_orient_clicked = ImExt::DrawCameraOrientation(cd.view, orient_center, 50.0f);

    ImVec2 mouse_pos          = ImGui::GetMousePos();
    float  dx                 = mouse_pos.x - orient_center.x;
    float  dy                 = mouse_pos.y - orient_center.y;
    bool   over_orient_widget = (dx * dx + dy * dy) <= (50.0f * 50.0f);

    if (m_hovered && ImGui::IsMouseClicked(0) && !gizmo_intercepted && !over_orient_widget)
    {
        ImVec2      win_pos      = ImGui::GetWindowPos();
        const float tb_half_w    = (2.0f * 28.0f + 4.0f) * 0.5f + 8.0f; // half total width + slop
        const float tb_cx        = win_pos.x + ImGui::GetWindowWidth() * 0.5f;
        bool        over_toolbar = (mouse_pos.x >= tb_cx - tb_half_w && mouse_pos.x <= tb_cx + tb_half_w &&
                                    mouse_pos.y >= win_pos.y && mouse_pos.y <= win_pos.y + 44.0f);

        if (!over_toolbar)
        {
            const ImExt::WorldRay ray    = ImExt::screen_to_world_ray(mouse_pos, vp_min, vp_sz, cd);
            const auto            radius = [](AssetID id) -> Optional<float>
            {
                const auto mesh = Renderer::get_resource_cache().find_mesh(static_cast<uint64_t>(id));
                return mesh ? Optional<float>{mesh->get_bounds_radius()} : NullOpt;
            };
            Entity hit_entity = pick_entity(*data->scene, {ray.origin, ray.dir}, radius);

            data->selected_entity = hit_entity;
        }
    }
}

void ViewportPanel::flush_resize()
{
    if (!m_resize_pending)
    {
        return;
    }

    SceneEditorContext* data = &m_context;
    data->viewport.view.resize(m_pending_extent.width, m_pending_extent.height);
    data->viewport.pixel_scale = m_pending_pixel_scale;
    m_fly_camera.set_aspect(static_cast<float>(m_pending_extent.width) / static_cast<float>(m_pending_extent.height));
    m_extent         = m_pending_extent;
    m_pixel_scale    = m_pending_pixel_scale;
    m_resize_pending = false;
}

} // namespace Ignis
