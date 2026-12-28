#pragma once

#include "Commands/KeyChord.h"

namespace Ignis
{

struct Action;

// The user's overrides of the default chords, by action name. Names nothing registered are kept.
class Keymap
{
public:
    KeyChord chord(const Action& action) const;
    bool     overrides(StringView name) const;
    void     bind(StringView name, KeyChord chord); // an empty chord unbinds
    void     reset(StringView name);

    // False, with nothing changed, when the file cannot be read. A missing file is not an error.
    bool load(const Path& file);
    bool save(const Path& file) const;

private:
    UnorderedMap<String, String> m_bindings;
};

} // namespace Ignis
