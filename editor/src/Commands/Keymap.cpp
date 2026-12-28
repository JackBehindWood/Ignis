#include <Ignis.h>
#include "Commands/Keymap.h"
#include "Commands/ActionRegistry.h"

#include <algorithm>
#include <fstream>
#include <yaml-cpp/yaml.h>

namespace Ignis
{

namespace
{

// The reverse of chord_label.
Optional<KeyChord> parse_chord(StringView text)
{
    constexpr Pair<StringView, Modifier> k_modifiers[] = {
        {"Ctrl+", Modifier::Ctrl}, {"Cmd+", Modifier::Super}, {"Alt+", Modifier::Alt}, {"Shift+", Modifier::Shift}};

    KeyChord chord;
    for (const auto& [prefix, mod] : k_modifiers)
    {
        if (text.starts_with(prefix))
        {
            chord.mods = chord.mods | mod;
            text.remove_prefix(prefix.size());
        }
    }

    constexpr KeyCode k_last_key = 400;
    for (KeyCode key = Key::Space; key < k_last_key; ++key)
    {
        const FixedInputString<32> name = chord_label({key, Modifier::None});
        if (text == name.c_str() && text != "?")
        {
            chord.key = key;
            return chord;
        }
    }
    return {};
}

} // namespace

KeyChord Keymap::chord(const Action& action) const
{
    const auto found = m_bindings.find(action.name);
    if (found == m_bindings.end())
    {
        return action.default_chord;
    }
    if (found->second.empty())
    {
        return {};
    }
    return parse_chord(found->second).value_or(action.default_chord);
}

bool Keymap::overrides(StringView name) const
{
    return m_bindings.contains(String(name));
}

void Keymap::bind(StringView name, KeyChord chord)
{
    m_bindings[String(name)] = chord_label(chord).c_str();
}

void Keymap::reset(StringView name)
{
    m_bindings.erase(String(name));
}

bool Keymap::load(const Path& file)
{
    if (!Filesystem::exists(file))
    {
        return true;
    }
    try
    {
        UnorderedMap<String, String> bindings;
        for (const auto& entry : YAML::LoadFile(file.string())["bindings"])
        {
            bindings[entry.first.as<String>()] = entry.second.as<String>();
        }
        m_bindings = std::move(bindings);
        return true;
    }
    catch (const YAML::Exception& error)
    {
        IG_WARN("{} is not a valid keymap: {}", file.string(), error.what());
        return false;
    }
}

bool Keymap::save(const Path& file) const
{
    Vector<String> names;
    names.reserve(m_bindings.size());
    for (const auto& [name, chord] : m_bindings)
    {
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());

    YAML::Emitter out;
    out << YAML::BeginMap << YAML::Key << "version" << YAML::Value << 1;
    out << YAML::Key << "bindings" << YAML::Value << YAML::BeginMap;
    for (const String& name : names)
    {
        out << YAML::Key << name << YAML::Value << YAML::DoubleQuoted << m_bindings.at(name);
    }
    out << YAML::EndMap << YAML::EndMap;

    std::error_code error;
    Filesystem::create_directories(file.parent_path(), error);
    std::ofstream stream(file);
    stream << out.c_str() << '\n';
    return stream.good();
}

} // namespace Ignis
