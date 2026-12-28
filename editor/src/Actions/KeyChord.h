#pragma once

#include <Ignis/Core/KeyCodes.h>
#include <Ignis/Input/InputSystem.h>

namespace Ignis
{

struct KeyChord
{
    KeyCode  key  = 0;
    Modifier mods = Modifier::None;

    bool     operator==(const KeyChord&) const = default;
    explicit operator bool() const
    {
        return key != 0;
    }
};

inline FixedInputString<32> chord_label(KeyChord chord)
{
    return chord ? InputSystem::format_binding({chord.key, chord.mods}) : FixedInputString<32>{};
}

} // namespace Ignis
