#include "edpch.h"
#include "Assets/EditorAssetManager.h"
#include "ViewportPanel.h"
#include <Ignis/Reflection/Engine.gen.h>
#include "Commands/SceneCommands.h"
#include "Editing/ViewCamera.h"
#include "Editing/ViewportLogic.h"
#include "UI/Panels/Editing/ViewportIconOverlay.h"
#include "UI/Panels/Editing/ViewportToolbar.h"

#include "Editing/SceneEditorContext.h"
#include "UI/ImExt/ImExt.h"
#include "Assets/EditorResourceCache.h"
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Rendering/Core/Renderer.h>
#include <Ignis/Rendering/Resources/StaticGeometryBatcher.h>
#include <Ignis/Core/Application.h>

namespace Ignis
{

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

    if (data->snap_request)
    {
        m_orient_clicked = *data->snap_request;
        data->snap_request.reset();
    }

    // Snap: start new animation from an orient widget click
    if (m_orient_clicked >= 0)
    {
        m_snap.start(m_orient_clicked, m_fly_camera.get_yaw(), m_fly_camera.get_pitch());
        m_orient_clicked = -1;
    }

    const bool flying = !m_context.viewport.game_view;

    // RMB cancels active snap
    if (flying && m_hovered && io.MouseClicked[1])
    {
        m_snap.cancel();
        m_fly_camera.on_mouse_button(Mouse::ButtonRight, true);
    }
    if (io.MouseReleased[1])
    {
        m_fly_camera.on_mouse_button(Mouse::ButtonRight, false);
    }
    const float scroll = InputSystem::get_scroll_delta();
    if (flying && m_hovered && scroll != 0.0f)
    {
        m_fly_camera.on_mouse_scroll(scroll);
    }

    m_fly_camera.on_mouse_move(io.MousePos.x, io.MousePos.y);

    const bool pressing_gizmo_shortcut =
        io.KeyShift && (ImGui::IsKeyDown(ImGuiKey_T) || ImGui::IsKeyDown(ImGuiKey_R) || ImGui::IsKeyDown(ImGuiKey_S));
    if (flying && !pressing_gizmo_shortcut)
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
        if (data->bookmark_request)
        {
            const Math::Vec3f position = m_fly_camera.get_camera_data().position;
            data->bookmarks.set(data->scene_key(), *data->bookmark_request,
                                {position, m_fly_camera.get_yaw(), m_fly_camera.get_pitch()});
            data->bookmarks.save();
            data->bookmark_request.reset();
        }

        if (data->view_request)
        {
            m_fly_camera.set_orientation(data->view_request->yaw, data->view_request->pitch);
            m_fly_camera.set_position(data->view_request->position);
            data->view_request.reset();
            data->viewport.view.reset_history();
        }

        if (data->focus_request)
        {
            const CameraData& cd   = m_fly_camera.get_camera_data();
            const Math::Vec3f diff = *data->focus_request - cd.position;
            float             dist = Math::max(diff.length(), 3.0f);
            m_fly_camera.focus_on(*data->focus_request, dist);
            data->focus_request.reset();
            data->viewport.view.reset_history();
        }

        const float      aspect  = m_extent.height ? static_cast<float>(m_extent.width) / m_extent.height : 1.0f;
        const ViewChoice choice  = choose_view(*data->scene, data->sim_state != SimulationState::Stopped, data->ejected,
                                               m_fly_camera.get_camera_data(), aspect);
        data->viewport.camera    = choice.camera;
        data->viewport.game_view = choice.game_view;
        m_no_play_camera         = choice.no_camera;
        if (choice.source != m_view_source)
        {
            m_view_source = choice.source;
            data->viewport.view.reset_history();
        }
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
            const Entity& selected = data->selected_entity;
            const AssetID material = hover->count > 0 && hover->items[0].kind == AssetKind::Texture &&
                                             selected.is_valid() && selected.has_component<MaterialComponent>()
                                         ? selected.get_component<MaterialComponent>().material_id
                                         : AssetID{0};
            if (material)
            {
                const Path file = EditorAssetManager::get().try_get_source_path(material);
                ImGui::SetTooltip("Drop to use on the selected entity\nIt gets its own copy of %s",
                                  file.filename().string().c_str());
            }
            else if (hint)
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

    // A drag ends with its release, or when what it drags is no longer in front of the user.
    if (m_handle_drag.active())
    {
        const Entity& selected = data->selected_entity;
        const bool    kept     = !data->viewport.game_view && selected.is_valid() &&
                                 selected.get_component<IDComponent>().id == m_handle_drag.entity();
        if (!kept || !ImGui::IsMouseDown(0))
        {
            m_handle_drag.end(*data->scene, data->dispatcher);
        }
    }

    if (data->viewport.game_view)
    {
        draw_toolbar_overlay(data);
        return;
    }
    if (m_no_play_camera)
    {
        ImGui::GetWindowDrawList()->AddText({vp_min.x + 12.0f, vp_min.y + vp_sz.y - 24.0f}, IM_COL32(255, 200, 80, 255),
                                            "No perspective primary camera");
    }

    bool gizmo_intercepted = false;

    const Vector<SceneIcon> icons =
        data->scene && data->icons_visible() ? scene_icons(*data->scene) : Vector<SceneIcon>{};
    draw_scene_icons(icons, data->selected_entity, cd, vp_min, vp_sz);

    if (!data->clean_view && data->selected_entity.is_valid() &&
        data->selected_entity.has_component<TransformComponent>())
    {
        const Math::Vec3f position = data->selected_entity.get_component<TransformComponent>().position;
        const float       arrow    = Math::max((position - cd.position).length() * 0.18f, 0.75f);
        const float       aspect   = vp_sz.y > 0.0f ? vp_sz.x / vp_sz.y : 1.0f;
        draw_entity_shapes(data->selected_entity, arrow, aspect, cd, vp_min, vp_sz);
        const bool handle_has_mouse = light_handle_input(arrow, vp_min, vp_sz);

        ImExt::GizmoCtx gctx;
        gctx.vp_min    = vp_min;
        gctx.vp_size   = vp_sz;
        gctx.view_proj = cd.view_projection;
        gctx.view      = cd.view;
        gctx.proj      = cd.projection;
        gctx.cam_pos   = cd.position;
        gctx.blocked   = handle_has_mouse;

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
        gizmo_intercepted  = gizmo_active || handle_has_mouse;
    }

    const bool over_toolbar = draw_toolbar_overlay(data);

    const ImVec2 orient_center{vp_min.x + vp_sz.x - 70.0f, vp_min.y + 70.0f};
    m_orient_clicked = ImExt::DrawCameraOrientation(cd.view, orient_center, 50.0f);

    ImVec2 mouse_pos          = ImGui::GetMousePos();
    float  dx                 = mouse_pos.x - orient_center.x;
    float  dy                 = mouse_pos.y - orient_center.y;
    bool   over_orient_widget = (dx * dx + dy * dy) <= (50.0f * 50.0f);

    if (scene_click() && !gizmo_intercepted && !over_orient_widget)
    {
        if (!over_toolbar)
        {
            const Ray  ray = screen_to_ray(cd, {mouse_pos.x, mouse_pos.y}, {vp_min.x, vp_min.y}, {vp_sz.x, vp_sz.y});
            const auto geometry = [](AssetID id)
            { return StaticGeometryBatcher::get().get_geometry(static_cast<uint64_t>(id)); };
            Entity hit_entity = pick_icon(icons, cd.view_projection, {vp_min.x, vp_min.y}, {vp_sz.x, vp_sz.y},
                                          {mouse_pos.x, mouse_pos.y}, data->selected_entity);
            if (!hit_entity.is_valid())
            {
                hit_entity = pick_entity(*data->scene, ray, geometry);
            }

            data->selected_entity = hit_entity;
        }
    }
}

bool ViewportPanel::scene_click() const
{
    const bool popup_open = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
    return m_hovered && ImGui::IsMouseClicked(0) && !popup_open;
}

bool ViewportPanel::light_handle_input(float arrow_length, ImVec2 vp_min, ImVec2 vp_size)
{
    SceneEditorContext&       data    = m_context;
    const CameraData&         camera  = data.viewport.camera;
    const Vector<LightHandle> handles = light_handles(data.selected_entity, arrow_length);
    const ImVec2              mouse   = ImGui::GetMousePos();

    Optional<LightHandle> hot;
    if (m_handle_drag.active())
    {
        hot = m_handle_drag.handle();
        if (ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            m_handle_drag.cancel(*data.scene);
        }
        else
        {
            const Ray ray = screen_to_ray(camera, {mouse.x, mouse.y}, {vp_min.x, vp_min.y}, {vp_size.x, vp_size.y});
            m_handle_drag.update(*data.scene, ray, arrow_length);
        }
    }
    else if (m_hovered && !ImExt::IsGizmoActive())
    {
        hot = pick_handle(handles, camera.view_projection, {vp_min.x, vp_min.y}, {vp_size.x, vp_size.y},
                          {mouse.x, mouse.y}, 8.0f);
        if (hot && scene_click())
        {
            m_handle_drag.begin(data.selected_entity, *hot);
        }
    }
    draw_light_handles(*data.scene, data.selected_entity, light_handles(data.selected_entity, arrow_length), hot,
                       camera, vp_min, vp_size);
    return hot.has_value();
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
