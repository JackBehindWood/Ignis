#include "edpch.h"
#include "UI/Panels/Editing/ViewportToolbar.h"
#include "Assets/EditorResourceCache.h"
#include "Commands/EditorActions.h"
#include "UI/ImExt/ActionMenu.h"
#include <Ignis/Settings/EngineSettingsManager.h>

namespace Ignis
{

namespace
{

// The popup of one of the left buttons, hung under it.
template <typename Draw>
void popup_below(const char* id, ImVec2 at, const Draw& draw)
{
    if (!ImGui::IsPopupOpen(id))
    {
        return;
    }
    ImGui::SetNextWindowPos(at);
    if (ImGui::BeginPopup(id))
    {
        draw();
        ImGui::EndPopup();
    }
}

String rendering_summary(const RenderSettings& settings)
{
    String text = settings.shading_path == ShadingPath::Deferred ? "Deferred" : "Forward+";
    if (settings.shading_path == ShadingPath::ForwardPlus && settings.msaa_samples > 1)
    {
        text += ", MSAA " + std::to_string(settings.msaa_samples) + "x";
    }
    if (settings.temporal_aa)
    {
        text += ", TAA";
    }
    return text;
}

void rendering_popup(SceneEditorContext& context)
{
    const ActionRegistry& actions  = context.actions;
    const RenderSettings& settings = EngineSettingsManager::get().settings().rendering;
    const bool            deferred = settings.shading_path == ShadingPath::Deferred;

    ImGui::SeparatorText("Shading");
    draw_menu(context.menus, actions, "Viewport/Shading");
    ImGui::SeparatorText("MSAA");
    if (deferred)
    {
        ImGui::TextDisabled("Deferred draws one sample");
    }
    draw_menu(context.menus, actions, "Viewport/MSAA");
    ImGui::SeparatorText("Temporal");
    draw_menu(context.menus, actions, "Viewport/Temporal");

    float sharpness = settings.sharpness;
    ImGui::BeginDisabled(!settings.temporal_aa);
    ImGui::SetNextItemWidth(120.0f);
    if (ImGui::SliderFloat("Sharpness", &sharpness, 0.0f, 1.0f, "%.2f"))
    {
        EngineSettings changed      = EngineSettingsManager::get().settings();
        changed.rendering.sharpness = sharpness;
        EngineSettingsManager::get().apply(changed);
    }
    ImGui::EndDisabled();
}

} // namespace

bool draw_toolbar_overlay(SceneEditorContext* data)
{
    auto& cache = EditorResourceCache::get();

    constexpr float k_padding   = 10.0f;
    constexpr float k_img_size  = 24.0f;
    constexpr float k_frame_pad = 2.0f;
    constexpr float k_btn_size  = k_img_size + 2.0f * k_frame_pad; // total button footprint: 28px
    constexpr float k_spacing   = 4.0f;

    const ImVec4 k_accent = {0.38f, 0.52f, 0.67f, 1.00f};

    const auto push_button_style = [&]
    {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {k_spacing, 0.0f});
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {k_frame_pad, k_frame_pad});
    };
    push_button_style();

    ImGui::PushStyleColor(ImGuiCol_Button, {0.08f, 0.08f, 0.08f, 0.72f});
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {0.22f, 0.22f, 0.22f, 0.88f});
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, {0.30f, 0.30f, 0.30f, 1.00f});

    const float window_width    = ImGui::GetWindowWidth();
    const float total_toolbar_w = 2.0f * k_btn_size + k_spacing;
    const float start_x         = (window_width - total_toolbar_w) * 0.5f;
    bool        hovered         = false;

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
        hovered |= ImGui::IsItemHovered();
        return clicked;
    };

    const bool            game      = data->viewport.game_view;
    const RenderSettings& rendering = EngineSettingsManager::get().settings().rendering;
    const uint32_t        mode      = data->viewport.view.debug_mode;
    const Action*         debug     = mode > 0 && mode < std::size(k_debug_view_names)
                                          ? data->actions.find(action_id(k_debug_view_names[mode]))
                                          : nullptr;

    // Camera, view mode and rendering, from the left edge. Each popup opens under its button.
    const auto menu_button = [&](const char* id, const char* popup, GRITexture2D* icon, bool accent,
                                 const char* tip) -> ImVec2
    {
        if (image_btn(id, icon, accent))
        {
            ImGui::OpenPopup(popup);
        }
        const ImVec2 below{ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y + k_spacing};
        if (ImGui::IsItemHovered() && !ImGui::IsPopupOpen(popup))
        {
            // Outside the toolbar's tight padding, so the text has room.
            ImGui::PopStyleVar(3);
            ImGui::SetTooltip("%s", tip);
            push_button_style();
        }
        return below;
    };

    ImGui::SetCursorPos({k_padding, k_padding});
    const ImVec2 camera_at = menu_button("##camera", "camera", cache.get_viewport_camera_icon(), game,
                                         game ? "Camera: game" : "Camera: editor");
    ImGui::SameLine();
    const String mode_tip = String("View mode: ") + (debug ? debug->label : "Lit");
    const ImVec2 mode_at =
        menu_button("##view_mode", "view_mode", cache.get_view_mode_icon(), debug != nullptr, mode_tip.c_str());
    ImGui::SameLine();
    const String rendering_tip = "Rendering: " + rendering_summary(rendering);
    const ImVec2 rendering_at =
        menu_button("##rendering", "rendering", cache.get_rendering_icon(), false, rendering_tip.c_str());

    // Narrow viewports: the play controls move down rather than overlap the buttons on the left.
    const bool crowded = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + k_spacing > start_x;
    ImGui::SetCursorPos({start_x, crowded ? k_padding + k_btn_size + k_spacing : k_padding});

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

    popup_below("camera", camera_at, [&] { draw_menu(data->menus, data->actions, "Viewport/Camera"); });
    popup_below("view_mode", mode_at, [&] { draw_menu(data->menus, data->actions, "Viewport/ViewMode"); });
    popup_below("rendering", rendering_at, [&] { rendering_popup(*data); });
    return hovered;
}

} // namespace Ignis
