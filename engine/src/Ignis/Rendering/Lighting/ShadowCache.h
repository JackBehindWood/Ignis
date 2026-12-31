#pragma once

#include "Ignis/Rendering/Lighting/Shadows.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"

#include <type_traits>

namespace Ignis
{

// What a tile would be drawn from, but for its casters, folded into one number.
class ShadowHash
{
public:
    template <typename T>
    void add(const T& value)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        const auto* bytes = reinterpret_cast<const uint8_t*>(&value);
        for (size_t i = 0; i < sizeof(T); ++i)
        {
            m_value = (m_value ^ bytes[i]) * 0x0000'0100'0000'01B3ull;
        }
    }

    uint64_t value() const
    {
        return m_value;
    }

private:
    uint64_t m_value = 0xCBF2'9CE4'8422'2325ull;
};

// Which atlas tiles already hold what they would be drawn with.
class ShadowCache
{
public:
    // False too when a caster has changed in the view since the tile was last found current.
    bool holds(const ShadowView& view, uint64_t hash, const RenderScene& scene);
    // Call once the tile has been drawn. Whatever it overlapped is gone.
    void store(const ShadowView& view, uint64_t hash, uint64_t version);
    void clear()
    {
        m_tiles.clear();
    }

private:
    struct Tile
    {
        uint32_t x = 0, y = 0, size = 0;
        bool     cascade = false;
        uint64_t hash    = 0;
        uint64_t version = 0;
    };
    Vector<Tile> m_tiles;
};

} // namespace Ignis
