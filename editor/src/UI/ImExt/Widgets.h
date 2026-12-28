#pragma once

#include <Ignis/Foundation/Foundation.h>

namespace ImExt
{

enum class Icon : uint8_t
{
    Back,
    Forward,
    Reload,
    NewFolder,
    Grid,
    List,
    More,
    Reset
};

// A square button with a drawn icon. `active` keeps it lit, for one of a set of modes.
bool IconButton(const char* id, Icon icon, const char* tooltip, bool active = false);

// A rounded toggle or link with a coloured marker when `accent` is set.
bool Pill(const char* label, bool active, ImU32 accent = 0);

enum class ButtonKind : uint8_t
{
    Primary,
    Danger,
    Secondary
};

bool DialogButton(const char* label, ButtonKind kind);

// Centred text for a view with nothing to show.
void EmptyState(const char* title, const char* hint = nullptr);

// Shades every other row; call before drawing a row of this height.
void RowStripe(int row, float height);

} // namespace ImExt
