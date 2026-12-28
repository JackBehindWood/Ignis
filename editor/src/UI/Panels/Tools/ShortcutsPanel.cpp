#include "edpch.h"
#include "ShortcutsPanel.h"

#ifdef ENGINE_IMGUI
namespace Ignis
{

namespace
{

// The keys a chord can be saved with: those InputSystem has a name for.
KeyCode key_code_of(ImGuiKey key)
{
    if (key >= ImGuiKey_A && key <= ImGuiKey_Z)
    {
        return static_cast<KeyCode>(Key::A + (key - ImGuiKey_A));
    }
    if (key >= ImGuiKey_0 && key <= ImGuiKey_9)
    {
        return static_cast<KeyCode>(Key::D0 + (key - ImGuiKey_0));
    }
    if (key >= ImGuiKey_F1 && key <= ImGuiKey_F24)
    {
        return static_cast<KeyCode>(Key::F1 + (key - ImGuiKey_F1));
    }
    switch (key)
    {
        case ImGuiKey_Space:
            return Key::Space;
        case ImGuiKey_Enter:
            return Key::Enter;
        case ImGuiKey_Tab:
            return Key::Tab;
        case ImGuiKey_Backspace:
            return Key::Backspace;
        case ImGuiKey_Delete:
            return Key::Delete;
        case ImGuiKey_Insert:
            return Key::Insert;
        case ImGuiKey_LeftArrow:
            return Key::Left;
        case ImGuiKey_RightArrow:
            return Key::Right;
        case ImGuiKey_UpArrow:
            return Key::Up;
        case ImGuiKey_DownArrow:
            return Key::Down;
        case ImGuiKey_PageUp:
            return Key::PageUp;
        case ImGuiKey_PageDown:
            return Key::PageDown;
        case ImGuiKey_Home:
            return Key::Home;
        case ImGuiKey_End:
            return Key::End;
        default:
            return 0;
    }
}

KeyChord pressed_chord()
{
    for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_NamedKey_END; ++key)
    {
        const KeyCode code = key_code_of(static_cast<ImGuiKey>(key));
        if (code == 0 || !ImGui::IsKeyPressed(static_cast<ImGuiKey>(key), false))
        {
            continue;
        }
        const ImGuiIO& io   = ImGui::GetIO();
        Modifier       mods = Modifier::None;
        // ImGui swaps Ctrl and Super on macOS.
        const bool swapped = io.ConfigMacOSXBehaviors;
        if (swapped ? io.KeySuper : io.KeyCtrl)
        {
            mods = mods | Modifier::Ctrl;
        }
        if (swapped ? io.KeyCtrl : io.KeySuper)
        {
            mods = mods | Modifier::Super;
        }
        if (io.KeyAlt)
        {
            mods = mods | Modifier::Alt;
        }
        if (io.KeyShift)
        {
            mods = mods | Modifier::Shift;
        }
        return {code, mods};
    }
    return {};
}

} // namespace

void ShortcutsPanel::draw()
{
    ImGui::TextDisabled("Click a shortcut, then press the new keys. Esc cancels.");
    if (!ImGui::BeginTable("##shortcuts", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY))
    {
        return;
    }
    ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Shortcut", ImGuiTableColumnFlags_WidthFixed, 200.0f);
    ImGui::TableSetupColumn("##buttons", ImGuiTableColumnFlags_WidthFixed, 130.0f);
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableHeadersRow();

    for (const ActionRegistry::Entry& entry : m_context.actions.entries())
    {
        draw_row(entry.action);
    }
    ImGui::EndTable();
}

void ShortcutsPanel::draw_row(const Action& action)
{
    ActionRegistry& actions = m_context.actions;
    Keymap&         keymap  = actions.keymap();
    const ActionID  id      = action_id(action.name);

    ImGui::PushID(action.name);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(action.label);
    ImGui::SameLine();
    ImGui::TextDisabled("%s", action.name);

    ImGui::TableNextColumn();
    const KeyChord             chord     = actions.chord(action);
    const FixedInputString<32> label     = chord_label(chord);
    const bool                 capturing = m_capturing == id;
    if (ImGui::Button(capturing ? "Press keys..." : (chord ? label.c_str() : "-"), {-1.0f, 0.0f}))
    {
        m_capturing = id;
    }
    const Vector<const Action*> conflicts = actions.conflicts(action, chord);
    for (const Action* other : conflicts)
    {
        ImGui::TextColored({1.0f, 0.6f, 0.2f, 1.0f}, "Also %s", other->name);
    }

    ImGui::TableNextColumn();
    if (ImGui::SmallButton("Clear"))
    {
        keymap.bind(action.name, {});
        actions.save_keymap();
    }
    ImGui::SameLine();
    ImGui::BeginDisabled(!keymap.overrides(action.name));
    if (ImGui::SmallButton("Reset"))
    {
        keymap.reset(action.name);
        actions.save_keymap();
    }
    ImGui::EndDisabled();

    if (m_capturing == id)
    {
        m_context.shortcuts.suspend();
        if (ImGui::IsKeyPressed(ImGuiKey_Escape))
        {
            m_capturing = {};
        }
        else if (const KeyChord pressed = pressed_chord())
        {
            keymap.bind(action.name, pressed);
            actions.save_keymap();
            m_capturing = {};
        }
    }
    ImGui::PopID();
}

} // namespace Ignis
#endif
