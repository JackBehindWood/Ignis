#include "edpch.h"
#include "CommandPalettePanel.h"

#include "Commands/ActionSearch.h"

namespace Ignis
{

CommandPalettePanel::CommandPalettePanel(SceneEditorContext& context)
    : m_context(context)
{
    m_context.actions.add(this, {.name          = "Editor.CommandPalette",
                                 .label         = "Command Palette",
                                 .default_chord = {Key::P, Modifier::Super | Modifier::Shift},
                                 .run           = [this]
                                 {
                                     m_query[0] = '\0';
                                     m_context.panels.open(k_info.id);
                                 }});
}

CommandPalettePanel::~CommandPalettePanel()
{
    m_context.actions.remove(this);
}

void CommandPalettePanel::draw()
{
#ifdef ENGINE_IMGUI
    if (ImGui::IsWindowAppearing())
    {
        ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(-1.0f);
    const bool entered = ImGui::InputText("##query", m_query, sizeof(m_query), ImGuiInputTextFlags_EnterReturnsTrue);

    const Vector<const Action*> found  = search_actions(m_context.actions, m_query);
    const Action*               chosen = entered && !found.empty() ? found.front() : nullptr;

    if (ImGui::BeginChild("##results"))
    {
        for (const Action* action : found)
        {
            ImGui::PushID(action->name);
            const bool enabled = m_context.actions.can_run(action_id(action->name));
            if (ImGui::Selectable(action->label, false, enabled ? 0 : ImGuiSelectableFlags_Disabled))
            {
                chosen = action;
            }
            const FixedInputString<32> shortcut = chord_label(m_context.actions.chord(*action));
            ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(shortcut.c_str()).x);
            ImGui::TextDisabled("%s", shortcut.c_str());
            ImGui::PopID();
        }
    }
    ImGui::EndChild();

    if (chosen || ImGui::IsKeyPressed(ImGuiKey_Escape))
    {
        m_context.panels.close(k_info.id);
        if (chosen)
        {
            m_context.actions.run(action_id(chosen->name));
        }
    }
#endif
}

} // namespace Ignis
