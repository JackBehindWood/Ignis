#include "edpch.h"
#include "RenderSettingsPanel.h"

#include "Editing/EditorModules.h"
#include "UI/ImExt/Widgets.h"
#include <Ignis/Settings/EngineSettingsManager.h>
#include <imgui.h>

namespace Ignis
{

namespace
{

constexpr ImVec4 k_accent = {0.38f, 0.52f, 0.67f, 1.00f};
constexpr float  k_width  = 440.0f;

struct Choice
{
    const char* label;
    const char* action;
};

// One of several, as a row of equal buttons with the current one lit.
template <size_t N>
void segmented(const ActionRegistry& actions, float width, const Choice (&choices)[N])
{
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const float each    = (width - spacing * (N - 1)) / N;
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
        if (ImGui::Button(choices[i].label, {each, 0.0f}))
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

// A checkbox that runs a toggling action and shows what it says.
void toggle(const ActionRegistry& actions, const char* label, const char* name, const char* tooltip)
{
    const Action* action = actions.find(action_id(name));
    bool          on     = action && action->checked && action->checked();
    if (ImGui::Checkbox(label, &on))
    {
        actions.run(action_id(name));
    }
    if (tooltip && ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("%s", tooltip);
    }
}

const EditorModule* module_named(StringView name)
{
    for (const EditorModule& module : k_editor_modules)
    {
        if (module.name == name)
        {
            return &module;
        }
    }
    return nullptr;
}

// An icon and a title, with the module's switch at the right. False when the module is off.
bool heading(float width, ImExt::Icon icon, const char* title, const EditorModule* module = nullptr)
{
    ImGui::Spacing();
    const float  left   = ImGui::GetCursorPosX();
    const float  height = ImGui::GetFrameHeight();
    const float  size   = ImGui::GetFontSize();
    const ImVec2 at     = ImGui::GetCursorScreenPos();
    ImExt::DrawIcon(ImGui::GetWindowDrawList(), icon, {at.x + size * 0.6f, at.y + height * 0.5f}, size * 0.6f,
                    ImGui::GetColorU32(ImGuiCol_Text));
    ImGui::SetCursorPosX(left + size * 1.7f);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(title);
    bool on = true;
    if (module)
    {
        on = !is_module_off(*module);
        ImGui::SameLine(left + width - height);
        if (ImGui::Checkbox("##module", &on))
        {
            toggle_module(*module);
        }
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip(on ? "Turn the module off" : "Turn the module on");
        }
    }
    ImGui::Separator();
    return on;
}

} // namespace

void draw_render_settings(SceneEditorContext& context)
{
    const ActionRegistry& actions  = context.actions;
    const RenderSettings& settings = EngineSettingsManager::get().settings().rendering;
    const float           width    = ImGui::GetContentRegionAvail().x;

    heading(width, ImExt::Icon::Shading, "Shading");
    segmented(actions, width, {{"Forward+", "View.Shading.ForwardPlus"}, {"Deferred", "View.Shading.Deferred"}});

    {
        ImGui::PushID("resolve");
        const bool on = heading(width, ImExt::Icon::Edges, "Anti-aliasing", module_named(ResolveModule::k_name));
        ImGui::BeginDisabled(!on);
        ImGui::TextDisabled("MSAA");
        segmented(actions, width, {{"Off", "View.MSAA.Off"}, {"2x", "View.MSAA.2x"}, {"4x", "View.MSAA.4x"}});
        if (settings.shading_path == ShadingPath::Deferred)
        {
            ImGui::TextDisabled("Deferred draws one sample");
        }
        toggle(actions, "Temporal", "View.TemporalAA", "Accumulates over frames, in this viewport");
        toggle(actions, "SMAA", "View.SMAA", "Smooths the edges of one frame, without history");
        float sharpness = settings.sharpness;
        ImGui::BeginDisabled(!settings.temporal_aa);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Sharpness");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(width - ImGui::GetCursorPosX() + ImGui::GetStyle().WindowPadding.x);
        if (ImGui::SliderFloat("##sharpness", &sharpness, 0.0f, 1.0f, "%.2f"))
        {
            EngineSettings changed      = EngineSettingsManager::get().settings();
            changed.rendering.sharpness = sharpness;
            EngineSettingsManager::get().apply(changed);
        }
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    {
        ImGui::PushID("shadow");
        // The quality counts without the module too: the basic shadows follow it.
        heading(width, ImExt::Icon::Shadow, "Soft shadows", module_named(ShadowModule::k_name));
        segmented(actions, width,
                  {{"Low", "View.ShadowQuality.Low"},
                   {"High", "View.ShadowQuality.High"},
                   {"Ultra", "View.ShadowQuality.Ultra"}});
        bool paged = EngineSettingsManager::get().settings().rendering.virtual_shadows;
        if (ImGui::Checkbox("Virtual shadow maps", &paged))
        {
            actions.run(action_id("View.VirtualShadows"));
        }
        ImGui::PopID();
    }
    {
        ImGui::PushID("atmosphere");
        const bool on = heading(width, ImExt::Icon::Sky, "Atmosphere and fog", module_named(AtmosphereModule::k_name));
        ImGui::BeginDisabled(!on);
        ImGui::TextDisabled("Fog quality");
        segmented(actions, width,
                  {{"Low", "View.VolumetricQuality.Low"},
                   {"High", "View.VolumetricQuality.High"},
                   {"Ultra", "View.VolumetricQuality.Ultra"}});
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    {
        ImGui::PushID("bounce");
        const bool on = heading(width, ImExt::Icon::Bounce, "Screen space light", module_named(BounceModule::k_name));
        ImGui::BeginDisabled(!on);
        segmented(actions, width,
                  {{"Low", "View.ScreenQuality.Low"},
                   {"High", "View.ScreenQuality.High"},
                   {"Ultra", "View.ScreenQuality.Ultra"}});
        toggle(actions, "In this viewport", "View.ScreenEffects",
               "Occlusion, bounce light and reflections, where the scene asks for them");
        ImGui::EndDisabled();
        ImGui::PopID();
    }
    {
        ImGui::PushID("post");
        const bool on = heading(width, ImExt::Icon::Grading, "Post processing", module_named(PostModule::k_name));
        ImGui::BeginDisabled(!on);
        toggle(actions, "In this viewport", "View.PostEffects", "Bloom, colour grading and vignette");
        ImGui::EndDisabled();
        toggle(actions, "Lock exposure", "View.LockExposure", "Holds auto exposure where it is");
        ImGui::PopID();
    }
}

void RenderSettingsPanel::push_window_style()
{
    const float room = ImGui::GetMainViewport()->Size.y * 0.9f;
    ImGui::SetNextWindowSizeConstraints({k_width, 0.0f}, {FLT_MAX, room});
    ImGui::SetNextWindowSize({k_width, 0.0f}, ImGuiCond_Appearing);
}

void RenderSettingsPanel::draw()
{
    draw_render_settings(m_context);
}

} // namespace Ignis
