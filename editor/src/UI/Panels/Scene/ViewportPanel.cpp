#include "edpch.h"
#include "ViewportPanel.h"
#include <Ignis/Reflection/Engine.gen.h>
#include "UI/Commands/SceneCommands.h"

#include "UI/SceneEditor/SceneEditorContext.h"
#include "UI/ImExt/ImExt.h"
#include "EditorResourceCache.h"
#include "UI/SceneEditor/EditorSceneOverlay.h"
#include <Ignis/Scene/SceneExtractor.h>
#include <Ignis/Rendering/Pipeline/SceneRenderer.h>
#include <Ignis/Scene/Entity.h>
#include <Ignis/Scene/Components/Components.h>
#include <Ignis/Rendering/Core/Renderer.h>
#include <Ignis/Rendering/Core/RenderSystem.h>
#include <Ignis/Rendering/Resources/RenderMesh.h>
#include <Ignis/Rendering/RenderGraph/RGBuilder.h>
#include <Ignis/Core/Application.h>

namespace Ignis
{

namespace
{

} // namespace

namespace Utils
{

static Entity pick_entity(Scene& scene, const ImExt::WorldRay& ray)
{
    using namespace Ignis;
    auto   view   = scene.registry().view<TransformComponent, MeshRendererComponent>();
    float  best_t = FLT_MAX;
    Entity hit    = {};

    Math::Vec3f ray_dir = ray.dir;
    ray_dir.normalize();

    for (auto [handle, tc, mrc] : view.each())
    {
        const uint64_t        key  = static_cast<uint64_t>(mrc.mesh_id);
        SharedPtr<RenderMesh> mesh = Renderer::get_resource_cache().find_mesh(key);
        if (!mesh)
        {
            continue;
        }

        const Math::Vec3f world_center = tc.position;
        const float       max_scale =
            Math::max(Math::abs(tc.scale.x), Math::max(Math::abs(tc.scale.y), Math::abs(tc.scale.z)));
        const float world_radius = mesh->get_bounds_radius() * max_scale;

        const Math::Vec3f oc   = ray.origin - world_center;
        const float       b    = oc.dot(ray_dir);
        const float       c    = oc.dot(oc) - world_radius * world_radius;
        const float       disc = b * b - c;

        if (disc < 0.0f)
        {
            continue;
        }
        float disc_sqrt = Math::sqrt(disc);
        float t         = -b - disc_sqrt;
        if (t < 0.0f)
        {
            t = -b + disc_sqrt; // Try the back-side of the sphere
        }

        if (t > 0.0f && t < best_t)
        {
            best_t = t;
            hit    = Entity{handle, &scene};
        }
    }
    return hit;
}

static void draw_toolbar_overlay(SceneEditorData* data)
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

    SimulationState sim   = *data->sim_state;
    GizmoMode&      gizmo = *data->gizmo;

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
            *data->sim_state = SimulationState::Playing;
        }
        ImGui::SameLine();
        draw_gizmo_btn();
    }
    else if (sim == SimulationState::Playing)
    {
        if (image_btn("##pause", cache.get_pause_icon(), false))
        {
            *data->sim_state = SimulationState::Paused;
        }
        ImGui::SameLine();
        if (image_btn("##stop", cache.get_stop_icon(), false))
        {
            *data->sim_state = SimulationState::Stopped;
        }
    }
    else // Paused
    {
        if (image_btn("##play", cache.get_play_icon(), false))
        {
            *data->sim_state = SimulationState::Playing;
        }
        ImGui::SameLine();
        if (image_btn("##stop", cache.get_stop_icon(), false))
        {
            *data->sim_state = SimulationState::Stopped;
        }
    }

    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(3);
}

} // namespace Utils

ViewportPanel::ViewportPanel()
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
        const Math::Vec4f clip = camera.view_projection * Math::Vec4f(transform.position, 1.0f);
        if (clip.w <= 0.0f)
        {
            continue;
        }
        const ImVec2 centre{vp_min.x + (clip.x / clip.w * 0.5f + 0.5f) * vp_size.x,
                            vp_min.y + (0.5f - clip.y / clip.w * 0.5f) * vp_size.y};
        const auto   channel = [](float value)
        { return static_cast<int>(Math::min(Math::max(value, 0.0f), 1.0f) * 255); };
        draw_list->AddImage(reinterpret_cast<ImTextureID>(icon->get_native_handle()),
                            {centre.x - k_half, centre.y - k_half}, {centre.x + k_half, centre.y + k_half}, {0, 0},
                            {1, 1},
                            IM_COL32(channel(light.color.x), channel(light.color.y), channel(light.color.z), 255));
    }
    draw_list->PopClipRect();
}

// Range and shape of the selected light, drawn over the scene.
static void draw_light_shapes(Entity entity, const CameraData& camera, ImVec2 vp_min, ImVec2 vp_size)
{
    if (!entity.has_component<TransformComponent>())
    {
        return;
    }
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    draw_list->PushClipRect(vp_min, {vp_min.x + vp_size.x, vp_min.y + vp_size.y}, true);

    constexpr ImU32 k_outer = IM_COL32(255, 210, 90, 220);
    constexpr ImU32 k_inner = IM_COL32(255, 210, 90, 110);

    const auto line = [&](const Math::Vec3f& a, const Math::Vec3f& b, ImU32 colour)
    {
        const Math::Vec4f ca = camera.view_projection * Math::Vec4f(a, 1.0f);
        const Math::Vec4f cb = camera.view_projection * Math::Vec4f(b, 1.0f);
        if (ca.w <= 0.01f || cb.w <= 0.01f)
        {
            return;
        }
        const auto screen = [&](const Math::Vec4f& c)
        {
            return ImVec2{vp_min.x + (c.x / c.w * 0.5f + 0.5f) * vp_size.x,
                          vp_min.y + (0.5f - c.y / c.w * 0.5f) * vp_size.y};
        };
        draw_list->AddLine(screen(ca), screen(cb), colour, 1.5f);
    };
    const auto circle =
        [&](const Math::Vec3f& centre, const Math::Vec3f& x, const Math::Vec3f& y, float radius, ImU32 colour)
    {
        constexpr int k_segments = 48;
        const auto    point      = [&](int i)
        {
            const float a = static_cast<float>(i) / k_segments * Math::tau;
            return centre + (x * Math::cos(a) + y * Math::sin(a)) * radius;
        };
        for (int i = 0; i < k_segments; ++i)
        {
            line(point(i), point(i + 1), colour);
        }
    };
    // Two axes perpendicular to a direction.
    const auto basis = [](const Math::Vec3f& d)
    {
        const Math::Vec3f up = Math::abs(d.y) < 0.99f ? Math::Vec3f{0, 1, 0} : Math::Vec3f{1, 0, 0};
        Math::Vec3f       x  = up.cross(d);
        Math::normalize(x);
        return Pair<Math::Vec3f, Math::Vec3f>{x, d.cross(x)};
    };

    const Math::Vec3f origin = entity.get_component<TransformComponent>().position;
    if (entity.has_component<PointLightComponent>())
    {
        const float r = entity.get_component<PointLightComponent>().radius;
        circle(origin, {1, 0, 0}, {0, 1, 0}, r, k_outer);
        circle(origin, {1, 0, 0}, {0, 0, 1}, r, k_outer);
        circle(origin, {0, 1, 0}, {0, 0, 1}, r, k_outer);
    }
    if (entity.has_component<SpotLightComponent>())
    {
        const SpotLightComponent& spot = entity.get_component<SpotLightComponent>();
        Math::Vec3f               d    = spot.direction;
        Math::normalize(d);
        const auto [x, y] = basis(d);
        const auto cone   = [&](float degrees, ImU32 colour)
        {
            const float angle = Math::radians(Math::clamp(degrees, 0.0f, 90.0f));
            const float depth = spot.radius * Math::cos(angle);
            const float width = spot.radius * Math::sin(angle);
            circle(origin + d * depth, x, y, width, colour);
            for (const Math::Vec3f& side : {x, x * -1.0f, y, y * -1.0f})
            {
                line(origin, origin + d * depth + side * width, colour);
            }
        };
        cone(spot.outer_cone_angle, k_outer);
        cone(spot.inner_cone_angle, k_inner);
    }
    if (entity.has_component<DirectionalLightComponent>())
    {
        Math::Vec3f d = entity.get_component<DirectionalLightComponent>().direction;
        Math::normalize(d);
        const auto [x, y]      = basis(d);
        const Math::Vec3f tip  = origin + d * 2.0f;
        const Math::Vec3f neck = origin + d * 1.6f;
        line(origin, tip, k_outer);
        for (const Math::Vec3f& side : {x, x * -1.0f, y, y * -1.0f})
        {
            line(tip, neck + side * 0.2f, k_outer);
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

void ViewportPanel::update(float ts, IWorkspaceData* ctx)
{
    ImGuiIO&         io   = ImGui::GetIO();
    SceneEditorData* data = static_cast<SceneEditorData*>(ctx);

    using namespace EditorActions;
    if (data && data->gizmo)
    {
        if (InputSystem::was_action_started(k_gizmo_translate))
        {
            *data->gizmo = GizmoMode::Translate;
        }
        else if (InputSystem::was_action_started(k_gizmo_rotate))
        {
            *data->gizmo = GizmoMode::Rotate;
        }
        else if (InputSystem::was_action_started(k_gizmo_scale))
        {
            *data->gizmo = GizmoMode::Scale;
        }
    }

    // Snap: start new animation from an orient widget click
    if (m_orient_clicked >= 0)
    {
        static constexpr float k_snap_yaw[6]   = {180.0f, 0.0f, -90.0f, -90.0f, -90.0f, 90.0f};
        static constexpr float k_snap_pitch[6] = {0.0f, 0.0f, -89.0f, 89.0f, 0.0f, 0.0f};
        m_snap_yaw_start                       = m_fly_camera.get_yaw();
        m_snap_pitch_start                     = m_fly_camera.get_pitch();
        m_snap_yaw_target                      = k_snap_yaw[m_orient_clicked];
        m_snap_pitch_target                    = k_snap_pitch[m_orient_clicked];
        m_snap_t                               = 0.0f;
        m_orient_clicked                       = -1;
    }

    // RMB cancels active snap
    if (m_hovered && io.MouseClicked[1])
    {
        m_snap_t = 1.0f;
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

    const bool pressing_gizmo_shortcut = InputSystem::is_action_triggered(k_gizmo_translate) ||
                                         InputSystem::is_action_triggered(k_gizmo_rotate) ||
                                         InputSystem::is_action_triggered(k_gizmo_scale);
    if (!pressing_gizmo_shortcut)
    {
        m_fly_camera.update(ts);
    }

    // Apply smooth snap (smoothstep over ~0.2s)
    // TODO: we should probably create an Editor Animation System, for things like this!
    if (m_snap_t < 1.0f)
    {
        m_snap_t      = Math::min(m_snap_t + ts * 5.0f, 1.0f);
        const float s = m_snap_t * m_snap_t * (3.0f - 2.0f * m_snap_t);

        float dyaw = m_snap_yaw_target - m_snap_yaw_start;
        while (dyaw > 180.0f)
        {
            dyaw -= 360.0f;
        }
        while (dyaw < -180.0f)
        {
            dyaw += 360.0f;
        }

        m_fly_camera.set_orientation(m_snap_yaw_start + dyaw * s,
                                     m_snap_pitch_start + (m_snap_pitch_target - m_snap_pitch_start) * s);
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

        data->camera_data = m_fly_camera.get_camera_data();
    }
}

void ViewportPanel::draw(IWorkspaceData* ctx)
{
    SceneEditorData*    data      = static_cast<SceneEditorData*>(ctx);
    SceneExtractor&     extractor = *data->extractor;
    SceneRenderer&      sr        = *data->scene_renderer;
    SceneView&          view      = *data->scene_view;
    EditorSceneOverlay& overlay   = *data->overlay;
    RGBuilder&          builder   = *data->builder;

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

    GRIViewport* viewport = Application::get().get_window().get_viewport();

    Renderer::begin_frame(viewport);

    GRICommandList& cmd = RenderSystem::get_command_list();

    Entity selected = (data->selected_entity && data->selected_entity->is_valid()) ? *data->selected_entity : Entity{};
    const RenderScene& rs = extractor.extract(*data->scene, data->camera_data);

    const SceneRenderHandles scene_handles = sr.render_scene(view, rs, builder);
    // Overlays draw after the tonemap, so their colours reach the screen unchanged.
    const auto [ldr_handle, depth_handle] = sr.render_tonemap(view, scene_handles, builder);
    overlay.draw_grid(view, ldr_handle, depth_handle, builder);

    if (selected.is_valid())
    {
        RGTextureHandle mask_rt = overlay.draw_selection_mask(view, selected, depth_handle, builder);
        if (mask_rt.is_valid())
        {
            overlay.draw_outline_composite(ldr_handle, mask_rt, builder);
        }
    }

    builder.execute(cmd);
    Renderer::end_frame();

    GRITexture2D* color_rt = view.get_output();
    if (color_rt)
    {
        ImTextureID tex_id = reinterpret_cast<ImTextureID>(color_rt->get_native_handle());
        ImGui::Image(tex_id, image_size);
    }

    if (auto target = ImExt::DragDrop::Target<AssetDragPayload>())
    {
        if (const auto* hover = target.peek())
        {
            bool has_mesh = false;
            bool has_tex  = false;
            bool has_mat  = false;
            for (uint32_t i = 0; i < hover->count; ++i)
            {
                const char* tl = hover->items[i].type_label;
                if (std::strcmp(tl, "MSH") == 0)
                {
                    has_mesh = true;
                }
                else if (std::strcmp(tl, "TEX") == 0)
                {
                    has_tex = true;
                }
                else if (std::strcmp(tl, "MAT") == 0)
                {
                    has_mat = true;
                }
            }
            const bool compat = has_mesh || has_tex || has_mat;
            ImVec2     rmin   = ImGui::GetItemRectMin();
            ImVec2     rmax   = ImGui::GetItemRectMax();
            ImU32      tint   = compat ? IM_COL32(100, 200, 100, 30) : IM_COL32(200, 80, 80, 30);
            ImGui::GetWindowDrawList()->AddRectFilled(rmin, rmax, tint);
            target.draw_compat_feedback(compat, rmin, rmax, 0.f);
            if (has_mesh)
            {
                ImGui::SetTooltip("Drop to spawn mesh");
            }
            else if (has_tex || has_mat)
            {
                ImGui::SetTooltip("Drop to assign to selected entity");
            }
        }
        if (const AssetDragPayload* p = target.accept())
        {
            auto& pm = ProjectManager::get();
            if (pm.is_open() && data->dispatcher)
            {
                for (uint32_t i = 0; i < p->count; ++i)
                {
                    const auto& item = p->items[i];
                    Path        abs  = pm.descriptor().root / pm.descriptor().asset_source_dir / item.rel_path;

                    if (std::strcmp(item.type_label, "MSH") == 0)
                    {
                        String name = Path(item.rel_path).stem().string();
                        data->dispatcher->commit(create_unique<SpawnMeshFromAssetCmd>(data->scene, abs, std::move(name),
                                                                                      data->selected_entity));
                    }
                    else if (std::strcmp(item.type_label, "TEX") == 0 && data->selected_entity &&
                             data->selected_entity->is_valid())
                    {
                        AssetID tex_id = EditorAssetManager::get().import_asset_at(abs, AssetType::Texture2D);
                        Entity& ent    = *data->selected_entity;
                        const Reflect::TypeInfo& type   = Reflect::TypeOf<MaterialComponent>::get();
                        Optional<String>         before = snapshot_component(ent, type);
                        if (!before)
                        {
                            ent.add_component<MaterialComponent>();
                        }
                        MaterialComponent& mc = ent.get_component<MaterialComponent>();
                        if (mc.material_id)
                        {
                            IG_WARN("Texture drop ignored: the entity uses a material asset");
                        }
                        else
                        {
                            mc.albedo_tex = tex_id;
                            commit_component(*data->dispatcher, *data->scene, ent, type, std::move(before));
                        }
                    }
                    else if (std::strcmp(item.type_label, "MAT") == 0 && data->selected_entity &&
                             data->selected_entity->is_valid())
                    {
                        AssetID mat_id = EditorAssetManager::get().import_asset_at(abs, AssetType::Material);
                        Entity& ent    = *data->selected_entity;
                        const Reflect::TypeInfo& type   = Reflect::TypeOf<MaterialComponent>::get();
                        Optional<String>         before = snapshot_component(ent, type);
                        if (!before)
                        {
                            ent.add_component<MaterialComponent>();
                        }
                        ent.get_component<MaterialComponent>().material_id = mat_id;
                        commit_component(*data->dispatcher, *data->scene, ent, type, std::move(before));
                    }
                }
            }
        }
    }

    m_hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByPopup);

    // Viewport bounds — valid after ImGui::Image above
    const ImVec2      vp_min = ImGui::GetItemRectMin();
    const ImVec2      vp_sz  = image_size;
    const CameraData& cd     = data->camera_data;

    bool gizmo_intercepted = false;

    if (data->scene)
    {
        draw_light_icons<DirectionalLightComponent>(*data->scene, cd, vp_min, vp_sz);
        draw_light_icons<PointLightComponent>(*data->scene, cd, vp_min, vp_sz);
        draw_light_icons<SpotLightComponent>(*data->scene, cd, vp_min, vp_sz);
    }

    if (data->selected_entity && data->selected_entity->is_valid() &&
        data->selected_entity->has_component<TransformComponent>())
    {
        draw_light_shapes(*data->selected_entity, cd, vp_min, vp_sz);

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
            m_gizmo_before = snapshot_component(*data->selected_entity, transform_type);
        }

        TransformComponent& tc = data->selected_entity->get_component<TransformComponent>();
        Math::Transformf    xf{tc.position, tc.rotation, tc.scale};

        if (ImExt::ManipulateTransform(xf, *data->gizmo, gctx))
        {
            tc.position = xf.position;
            tc.rotation = xf.rotation;
            tc.scale    = xf.scale;
        }

        const bool gizmo_active = ImExt::IsGizmoActive();

        if (!gizmo_active && m_gizmo_was_active && data->dispatcher)
        {
            commit_component(*data->dispatcher, *data->scene, *data->selected_entity, transform_type, m_gizmo_before);
        }

        m_gizmo_was_active = gizmo_active;
        gizmo_intercepted  = gizmo_active;
    }

    if (data->sim_state && data->gizmo)
    {
        Utils::draw_toolbar_overlay(data);
    }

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
            const ImExt::WorldRay ray        = ImExt::screen_to_world_ray(mouse_pos, vp_min, vp_sz, cd);
            Entity                hit_entity = Utils::pick_entity(*data->scene, ray);

            *data->selected_entity = hit_entity;
        }
    }
}

void ViewportPanel::flush_resize(IWorkspaceData* ctx)
{
    if (!m_resize_pending)
    {
        return;
    }

    SceneEditorData* data = static_cast<SceneEditorData*>(ctx);
    data->scene_view->resize(m_pending_extent.width, m_pending_extent.height);
    data->overlay->resize(m_pending_extent.width, m_pending_extent.height, m_pending_pixel_scale);
    m_fly_camera.set_aspect(static_cast<float>(m_pending_extent.width) / static_cast<float>(m_pending_extent.height));
    m_extent         = m_pending_extent;
    m_pixel_scale    = m_pending_pixel_scale;
    m_resize_pending = false;
}

} // namespace Ignis
