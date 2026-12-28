#pragma once

#include <cstdint>

namespace Ignis
{

using PanelId = uint32_t;

enum class PanelKind : uint8_t
{
    Docked,    // part of the dock layout, always open
    Closeable, // docked, opened and closed on demand
    Popup      // floating, closed until opened from the Window menu
};

struct PanelInfo
{
    PanelId     id;
    const char* title; // the string passed to ImGui::Begin()
    PanelKind   kind;
};

// Panels that commands open.
inline constexpr PanelId k_material_editor_panel = 8;

} // namespace Ignis
