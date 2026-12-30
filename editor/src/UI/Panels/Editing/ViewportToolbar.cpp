#include "edpch.h"
#include "UI/Panels/Editing/ViewportToolbar.h"
#include "Assets/EditorResourceCache.h"
#include "Commands/EditorActions.h"
#include "UI/ImExt/ActionMenu.h"
#include <Ignis/Settings/EngineSettingsManager.h>
#include <imgui_internal.h>

namespace Ignis
{

namespace
{

constexpr ImVec4 k_accent      = {0.38f, 0.52f, 0.67f, 1.00f};
constexpr float  k_popup_width = 240.0f;

// The popup of one of the left buttons, hung under it.
template <typename Draw>
void popup_below(const char* id, ImVec2 at, const Draw& draw)
{
    if (!ImGui::IsPopupOpen(id))
    {
        return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {12.0f, 10.0f});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {6.0f, 8.0f});
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {8.0f, 5.0f});
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 6.0f);
    ImGui::SetNextWindowPos(at);
    ImGui::SetNextWindowSizeConstraints({k_popup_width, 0.0f}, {FLT_MAX, FLT_MAX});
    if (ImGui::BeginPopup(id))
    {
        draw();
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(5);
}

// A separator heading like any other, with an arrow, that folds what is under it. True while open.
bool folding_heading(const char* name, bool holds_current)
{
    ImGuiStorage* storage = ImGui::GetStateStorage();
    const ImGuiID id      = ImGui::GetID(name);
    if (holds_current && ImGui::IsWindowAppearing())
    {
        storage->SetBool(id, true);
    }
    bool open = storage->GetBool(id, false);

    const float size = ImGui::GetFontSize() * 0.5f;
    const float gap  = ImGui::GetStyle().ItemInnerSpacing.x;
    ImGui::SeparatorTextEx(0, name, name + std::strlen(name), size + gap);
    if (ImGui::IsItemClicked())
    {
        open = !open;
        storage->SetBool(id, open);
    }

    const ImVec2 min    = ImGui::GetItemRectMin();
    const ImVec2 centre = {min.x + ImGui::GetStyle().SeparatorTextPadding.x + ImGui::CalcTextSize(name).x + gap +
                               size * 0.5f,
                           (min.y + ImGui::GetItemRectMax().y) * 0.5f};
    const float  half   = size * 0.5f;
    const ImU32  colour = ImGui::GetColorU32(ImGui::IsItemHovered() ? ImGuiCol_Text : ImGuiCol_TextDisabled);
    ImDrawList*  draw   = ImGui::GetWindowDrawList();
    if (open)
    {
        draw->AddTriangleFilled({centre.x - half, centre.y - half * 0.6f}, {centre.x + half, centre.y - half * 0.6f},
                                {centre.x, centre.y + half * 0.8f}, colour);
    }
    else
    {
        draw->AddTriangleFilled({centre.x - half * 0.6f, centre.y - half}, {centre.x + half * 0.8f, centre.y},
                                {centre.x - half * 0.6f, centre.y + half}, colour);
    }
    return open;
}

// A menu's sections, each under its name. Folding ones start shut, but for the one holding the current choice.
void titled_menu(const SceneEditorContext& context, StringView name, bool folding)
{
    const Menu* menu = context.menus.find(name);
    if (!menu)
    {
        return;
    }
    for (const MenuSection& section : menu->sections)
    {
        if (!section.name.empty() && folding)
        {
            const auto current = [&](const MenuEntry& entry)
            {
                const Action* action = context.actions.find(entry.action);
                return action && action->checked && action->checked();
            };
            if (!folding_heading(section.name.c_str(),
                                 std::any_of(section.entries.begin(), section.entries.end(), current)))
            {
                continue;
            }
        }
        else if (!section.name.empty())
        {
            ImGui::SeparatorText(section.name.c_str());
        }
        for (const MenuEntry& entry : section.entries)
        {
            action_menu_item(context.actions, entry.action);
        }
    }
}

struct Choice
{
    const char* label;
    const char* action;
};

// One of several, as a row of equal buttons with the current one lit.
template <size_t N>
void segmented(const ActionRegistry& actions, const Choice (&choices)[N])
{
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float width   = (ImGui::GetContentRegionAvail().x - spacing * (N - 1)) / N;
    for (size_t i = 0; i < N; ++i)
    {
        const ActionID id     = action_id(choices[i].action);
        const Action*  action = actions.find(id);
        const bool     chosen = action && action->checked && action->checked();
        if (i > 0)
        {
            ImGui::SameLine();
        }
        ImGui::BeginDisabled(!actions.can_run(id));
        if (chosen)
        {
            ImGui::PushStyleColor(ImGuiCol_Button, k_accent);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, k_accent);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, k_accent);
        }
        if (ImGui::Button(choices[i].label, {width, 0.0f}))
        {
            actions.run(id);
        }
        if (chosen)
        {
            ImGui::PopStyleColor(3);
        }
        ImGui::EndDisabled();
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

    ImGui::SeparatorText("Shading");
    segmented(actions, {{"Forward+", "View.Shading.ForwardPlus"}, {"Deferred", "View.Shading.Deferred"}});

    ImGui::SeparatorText("MSAA");
    segmented(actions, {{"Off##msaa", "View.MSAA.Off"}, {"2x", "View.MSAA.2x"}, {"4x", "View.MSAA.4x"}});
    if (settings.shading_path == ShadingPath::Deferred)
    {
        ImGui::TextDisabled("Deferred draws one sample");
    }

    ImGui::SeparatorText("Temporal anti-aliasing");
    bool temporal = settings.temporal_aa;
    if (ImGui::Checkbox("Enabled", &temporal))
    {
        actions.run(action_id("View.TemporalAA"));
    }
    float sharpness = settings.sharpness;
    ImGui::BeginDisabled(!settings.temporal_aa);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Sharpness");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::SliderFloat("##sharpness", &sharpness, 0.0f, 1.0f, "%.2f"))
    {
        EngineSettings changed      = EngineSettingsManager::get().settings();
        changed.rendering.sharpness = sharpness;
        EngineSettingsManager::get().apply(changed);
    }
    ImGui::EndDisabled();

    ImGui::SeparatorText("Shadows");
    segmented(actions, {{"Low##shadow", "View.ShadowQuality.Low"},
                        {"High##shadow", "View.ShadowQuality.High"},
                        {"Ultra##shadow", "View.ShadowQuality.Ultra"}});

    ImGui::SeparatorText("Fog");
    segmented(actions, {{"Low##fog", "View.VolumetricQuality.Low"},
                        {"High##fog", "View.VolumetricQuality.High"},
                        {"Ultra##fog", "View.VolumetricQuality.Ultra"}});

    ImGui::SeparatorText("Screen effects");
    segmented(actions, {{"Low##screen", "View.ScreenQuality.Low"},
                        {"High##screen", "View.ScreenQuality.High"},
                        {"Ultra##screen", "View.ScreenQuality.Ultra"}});
    bool screen = context.viewport.view.screen_effects;
    if (ImGui::Checkbox("In this viewport", &screen))
    {
        actions.run(action_id("View.ScreenEffects"));
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Occlusion, bounce light and reflections, where the scene asks for them");
    }

    ImGui::SeparatorText("Image");
    bool effects = context.viewport.view.post_effects;
    if (ImGui::Checkbox("Post effects", &effects))
    {
        actions.run(action_id("View.PostEffects"));
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Bloom, colour grading and vignette, in this viewport");
    }
    bool locked = context.viewport.view.lock_exposure;
    if (ImGui::Checkbox("Lock exposure", &locked))
    {
        actions.run(action_id("View.LockExposure"));
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Holds auto exposure where it is");
    }
}

void camera_popup(const SceneEditorContext& context)
{
    titled_menu(context, "Viewport/Camera", false);
    if (context.sim_state == SimulationState::Stopped)
    {
        ImGui::TextDisabled("Press Play to use the game camera");
    }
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

    ImGui::SameLine();
    if (image_btn("##clean_view", cache.get_clean_view_icon(), data->clean_view))
    {
        data->actions.run(action_id("View.CleanView"));
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::PopStyleVar(3);
        ImGui::SetTooltip("Clean view: hide grid, icons, outline and gizmos (Shift+G)");
        push_button_style();
    }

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

    popup_below("camera", camera_at, [&] { camera_popup(*data); });
    popup_below("view_mode", mode_at, [&] { titled_menu(*data, "Viewport/ViewMode", true); });
    popup_below("rendering", rendering_at, [&] { rendering_popup(*data); });
    return hovered;
}

} // namespace Ignis
