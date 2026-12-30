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
    Exposure,
    Bloom,
    Tonemap,
    Grading,
    Vignette,
    Shadow,
    Occlusion,
    Bounce,
    Reflection,
    Sky,
    Fog
};

// The same drawing without the button, `radius` from the centre to the edge.
void DrawIcon(ImDrawList* draw, Icon icon, ImVec2 centre, float radius, ImU32 colour);

// A square button with a drawn icon. `active` keeps it lit, for one of a set of modes.
bool IconButton(const char* id, Icon icon, const char* tooltip, bool active = false);

// A rounded toggle or link with a coloured marker when `accent` is set.
bool Pill(const char* label, bool active, ImU32 accent = 0);

// A hue disc with a puck dragged within it; double-click puts it back in the middle. True when it moved.
bool ColourDisc(const char* id, Ignis::Math::Vec2f& puck, float radius);

enum class ButtonKind : uint8_t
{
    Primary,
    Danger,
    Secondary
};

bool DialogButton(const char* label, ButtonKind kind);

// A bare undo arrow for a changed value; a soft disc shows behind it on hover.
bool ResetButton(const char* id, const char* tooltip);

// Sliders that also take a typed value on double-click.
bool SliderFloat(const char* label, float* value, float min, float max, const char* format = "%.3f");
bool SliderAngle(const char* label, float* radians);
// True while a click on one of them may still become a double-click, so it is not yet a finished edit.
bool SliderAwaitingDoubleClick();

// Centred text for a view with nothing to show.
void EmptyState(const char* title, const char* hint = nullptr);

// Shades every other row; call before drawing a row of this height.
void RowStripe(int row, float height);

} // namespace ImExt
