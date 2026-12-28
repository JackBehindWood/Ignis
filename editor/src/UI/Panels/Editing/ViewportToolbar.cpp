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

// A button naming the current choice, which opens a popup of the others. True when the mouse is on it.
template <typename Draw>
bool dropdown(const char* id, const char* label, const Draw& draw)
{
    const String text = String(label) + "  v##" + id;
    if (ImGui::Button(text.c_str()))
    {
        ImGui::OpenPopup(id);
    }
    const bool hovered = ImGui::IsItemHovered();
    if (ImGui::BeginPopup(id))
    {
        draw();
        ImGui::EndPopup();
    }
    return hovered;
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

// Camera, view mode and rendering, from the left edge.
bool draw_view_dropdowns(SceneEditorContext& context, float top)
{
    const bool            game     = context.viewport.game_view;
    const RenderSettings& settings = EngineSettingsManager::get().settings().rendering;
    const uint32_t        mode     = context.viewport.view.debug_mode;

    String rendering = settings.shading_path == ShadingPath::Deferred ? "Deferred" : "Forward+";
    if (settings.shading_path == ShadingPath::ForwardPlus && settings.msaa_samples > 1)
    {
        rendering += " | MSAA " + std::to_string(settings.msaa_samples) + "x";
    }
    if (settings.temporal_aa)
    {
        rendering += " | TAA";
    }
    const Action* mode_action =
        mode < std::size(k_debug_view_names) ? context.actions.find(action_id(k_debug_view_names[mode])) : nullptr;
    const char* mode_label = mode == 0 || !mode_action ? "Lit" : mode_action->label;

    ImGui::SetCursorPos({10.0f, top});
    bool hovered = dropdown("camera", game ? "Game camera" : "Perspective",
                            [&] { draw_menu(context.menus, context.actions, "Viewport/Camera"); });
    ImGui::SameLine();
    hovered |=
        dropdown("view_mode", mode_label, [&] { draw_menu(context.menus, context.actions, "Viewport/ViewMode"); });
    ImGui::SameLine();
    hovered |= dropdown("rendering", rendering.c_str(), [&] { rendering_popup(context); });
    return hovered;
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

    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {k_spacing, 0.0f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {k_frame_pad, k_frame_pad});

    ImGui::PushStyleColor(ImGuiCol_Button, {0.08f, 0.08f, 0.08f, 0.72f});
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {0.22f, 0.22f, 0.22f, 0.88f});
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, {0.30f, 0.30f, 0.30f, 1.00f});

    const float window_width    = ImGui::GetWindowWidth();
    const float total_toolbar_w = 2.0f * k_btn_size + k_spacing;
    const float start_x         = (window_width - total_toolbar_w) * 0.5f;
    bool        hovered         = draw_view_dropdowns(*data, k_padding);
    // Narrow viewports: the play controls move down rather than overlap the dropdowns.
    const bool crowded = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + k_spacing > start_x;
    ImGui::SetCursorPos({start_x, crowded ? k_padding + k_btn_size + k_spacing : k_padding});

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
    return hovered;
}

} // namespace Ignis
