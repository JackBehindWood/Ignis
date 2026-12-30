#pragma once

#include "Ignis/Rendering/Lighting/Environment.h"

#include <algorithm>

namespace Ignis
{

// The name a sky's maps go by; those with the sun painted out of their light are others.
inline String environment_name(const String& sky, bool sunless)
{
    return sunless && !sky.empty() ? sky + "|sunless" : sky;
}

// The maps of each photographed sky that has been loaded, by the name a scene gives it. An entry without maps is a
// black sky. The unnamed one is what a host installs for a sky that names nothing.
class EnvironmentRegistry
{
public:
    static constexpr uint32_t k_spare = 2; // kept beside those in use

    void set(const String& key, EnvironmentMaps maps)
    {
        m_entries[key] = {std::move(maps), ++m_uses, m_frame};
        trim();
    }

    // Null when the key has not been set. Finding marks the sky as in use.
    const EnvironmentMaps* find(const String& key)
    {
        const auto found = m_entries.find(key);
        if (found == m_entries.end())
        {
            return nullptr;
        }
        found->second.used  = ++m_uses;
        found->second.frame = m_frame;
        return &found->second.maps;
    }

    void erase(const String& key)
    {
        m_entries.erase(key);
    }
    void clear()
    {
        m_entries.clear();
    }
    void advance_frame()
    {
        ++m_frame;
    }

    // Drops all but the most recently used of the skies no recent frame drew.
    void trim()
    {
        Vector<Pair<uint64_t, String>> idle;
        for (const auto& [key, entry] : m_entries)
        {
            if (!key.empty() && m_frame - entry.frame > 1)
            {
                idle.emplace_back(entry.used, key);
            }
        }
        std::sort(idle.begin(), idle.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
        for (size_t i = k_spare; i < idle.size(); ++i)
        {
            m_entries.erase(idle[i].second);
        }
    }

private:
    struct Entry
    {
        EnvironmentMaps maps;
        uint64_t        used  = 0;
        uint64_t        frame = 0;
    };

    UnorderedMap<String, Entry> m_entries;
    uint64_t                    m_uses  = 0;
    uint64_t                    m_frame = 0;
};

} // namespace Ignis
