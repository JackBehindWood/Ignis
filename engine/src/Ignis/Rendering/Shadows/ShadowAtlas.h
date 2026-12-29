#pragma once

#include "Ignis/Rendering/Lighting/LightData.h"

namespace Ignis
{

// The tiles one light asks for. Sizes are powers of two from k_min_shadow_tile up.
struct ShadowRequest
{
    uint64_t key   = 0;
    uint32_t count = 1;
    uint32_t size  = 512;
};

struct ShadowGrant
{
    Array<uint32_t, 6> x{};
    Array<uint32_t, 6> y{};
    uint32_t           count = 0;
    uint32_t           size  = 0;
    float              fade  = 1.0f; // how much of the shadow shows
};

inline constexpr uint32_t k_min_shadow_tile = 128;

// Where each local light's shadow maps live, carried from frame to frame. A light keeps its place while it can, and
// fades when it gains or loses one to another.
class ShadowAtlas
{
public:
    explicit ShadowAtlas(uint32_t side = 4096, uint32_t max_views = k_max_local_shadows)
        : m_cells(side / k_min_shadow_tile),
          m_max_views(max_views)
    {
    }

    // `requests` holds every light that wants a shadow this frame, most important first.
    void update(const Vector<ShadowRequest>& requests, float delta_time);

    const ShadowGrant* find(uint64_t key) const;

private:
    struct Entry
    {
        ShadowGrant grant; // count 0 while waiting for room
        bool        placed = false;
    };

    bool place(ShadowGrant& grant, Vector<uint8_t>& used) const;
    void mark(const ShadowGrant& grant, Vector<uint8_t>& used) const;

    UnorderedMap<uint64_t, Entry> m_entries;
    uint32_t                      m_cells;
    uint32_t                      m_max_views;
};

} // namespace Ignis
