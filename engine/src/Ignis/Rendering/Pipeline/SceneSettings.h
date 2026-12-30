#pragma once

#include <Ignis/Foundation/Foundation.h>
#include <Ignis/Foundation/TypeHash.h>

namespace Ignis
{

// A scene's settings, one value of each type, so that a module's need no field in the core.
class SceneSettings
{
public:
    SceneSettings() = default;
    SceneSettings(const SceneSettings& other)
    {
        *this = other;
    }
    SceneSettings& operator=(const SceneSettings& other)
    {
        m_values.clear();
        for (const auto& [type, value] : other.m_values)
        {
            m_values[type] = value->clone();
        }
        return *this;
    }
    SceneSettings(SceneSettings&&)            = default;
    SceneSettings& operator=(SceneSettings&&) = default;

    // Made on first use, and kept from then on: a frame that sets it again allocates nothing.
    template <typename Settings>
    Settings& of()
    {
        UniquePtr<Value>& slot = m_values[type_hash<Settings>()];
        if (!slot)
        {
            slot = create_unique<Held<Settings>>();
        }
        return static_cast<Held<Settings>&>(*slot).settings;
    }

    // The defaults where none were set.
    template <typename Settings>
    const Settings& get() const
    {
        static const Settings k_default{};
        const auto            found = m_values.find(type_hash<Settings>());
        return found != m_values.end() ? static_cast<const Held<Settings>&>(*found->second).settings : k_default;
    }

private:
    struct Value
    {
        virtual ~Value()                       = default;
        virtual UniquePtr<Value> clone() const = 0;
    };
    template <typename Settings>
    struct Held final : Value
    {
        Settings settings{};

        UniquePtr<Value> clone() const override
        {
            UniquePtr<Held> copy = create_unique<Held>();
            copy->settings       = settings;
            return copy;
        }
    };

    UnorderedMap<uint32_t, UniquePtr<Value>> m_values;
};

} // namespace Ignis
