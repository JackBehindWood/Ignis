#include "igpch.h"
#include "ShadowAtlas.h"

namespace Ignis
{

namespace
{

constexpr float k_fade_seconds = 0.25f;

// The x of a Morton index; shifted by one, the y.
uint32_t even_bits(uint32_t v)
{
    uint32_t result = 0;
    for (uint32_t bit = 0; bit < 16; ++bit)
    {
        result |= ((v >> (2 * bit)) & 1u) << bit;
    }
    return result;
}

} // namespace

void ShadowAtlas::mark(const ShadowGrant& grant, Vector<uint8_t>& used) const
{
    const uint32_t side = grant.size / k_min_shadow_tile;
    for (uint32_t i = 0; i < grant.count; ++i)
    {
        for (uint32_t y = 0; y < side; ++y)
        {
            for (uint32_t x = 0; x < side; ++x)
            {
                used[(grant.y[i] / k_min_shadow_tile + y) * m_cells + grant.x[i] / k_min_shadow_tile + x] = 1;
            }
        }
    }
}

// Aligned places in Morton order: allocating largest first, whatever fits by area fits.
bool ShadowAtlas::place(ShadowGrant& grant, Vector<uint8_t>& used) const
{
    const uint32_t side  = grant.size / k_min_shadow_tile;
    uint32_t       found = 0;
    for (uint32_t i = 0; found < grant.count && i < m_cells * m_cells; i += side * side)
    {
        const uint32_t x = even_bits(i);
        const uint32_t y = even_bits(i >> 1);
        if (used[y * m_cells + x])
        {
            continue;
        }
        bool free = true;
        for (uint32_t v = 0; v < side && free; ++v)
        {
            for (uint32_t u = 0; u < side && free; ++u)
            {
                free = !used[(y + v) * m_cells + x + u];
            }
        }
        if (!free)
        {
            continue;
        }
        grant.x[found] = x * k_min_shadow_tile;
        grant.y[found] = y * k_min_shadow_tile;
        ShadowGrant one;
        one.count = 1;
        one.size  = grant.size;
        one.x[0]  = grant.x[found];
        one.y[0]  = grant.y[found];
        mark(one, used);
        ++found;
    }
    return found == grant.count;
}

void ShadowAtlas::update(const Vector<ShadowRequest>& requests, float delta_time)
{
    const float step = delta_time > 0.0f ? delta_time / k_fade_seconds : 1.0f;

    UnorderedMap<uint64_t, Entry> next;
    for (const ShadowRequest& request : requests)
    {
        const auto last  = m_entries.find(request.key);
        Entry      entry = last == m_entries.end() ? Entry{} : last->second;
        next.emplace(request.key, entry);
    }

    uint32_t       views      = 0;
    uint32_t       area       = 0;
    const uint32_t total_area = m_cells * m_cells;
    const auto     cost       = [](const ShadowRequest& r)
    { return r.count * (r.size / k_min_shadow_tile) * (r.size / k_min_shadow_tile); };
    const auto take = [&](const ShadowRequest& request)
    {
        if (views + request.count > m_max_views || area + cost(request) > total_area)
        {
            return false;
        }
        views += request.count;
        area += cost(request);
        return true;
    };

    // Who would have tiles if nobody held any.
    Vector<bool> wanted(requests.size());
    for (size_t i = 0; i < requests.size(); ++i)
    {
        wanted[i] = take(requests[i]);
    }
    views = 0;
    area  = 0;

    Vector<ShadowRequest> admitted;
    // Holders that are not wanted keep their tiles while they fade out.
    for (size_t i = 0; i < requests.size(); ++i)
    {
        Entry& entry = next[requests[i].key];
        if (!wanted[i] && entry.placed)
        {
            entry.grant.fade -= step;
            if (entry.grant.fade > 1e-4f)
            {
                const ShadowRequest held{requests[i].key, entry.grant.count, entry.grant.size};
                take(held);
                admitted.push_back(held);
            }
        }
    }
    // Then holders, so that nobody loses a tile to a newcomer without fading.
    for (const bool holders : {true, false})
    {
        for (size_t i = 0; i < requests.size(); ++i)
        {
            if (wanted[i] && next[requests[i].key].placed == holders && take(requests[i]))
            {
                admitted.push_back(requests[i]);
                Entry&     entry   = next[requests[i].key];
                const bool waiting = !entry.placed && m_entries.contains(requests[i].key);
                if (waiting)
                {
                    entry.grant.fade = 0.0f;
                }
                entry.grant.fade = Math::min(1.0f, entry.grant.fade + (entry.placed || waiting ? step : 0.0f));
            }
        }
    }

    std::stable_sort(admitted.begin(), admitted.end(),
                     [](const ShadowRequest& a, const ShadowRequest& b) { return a.size > b.size; });

    Vector<uint8_t> used(total_area, 0);
    const auto      stays = [&](const ShadowRequest& request)
    {
        const Entry& entry = next[request.key];
        return entry.placed && entry.grant.count == request.count && entry.grant.size == request.size;
    };
    for (const ShadowRequest& request : admitted)
    {
        if (stays(request))
        {
            mark(next[request.key].grant, used);
        }
    }
    bool fits = true;
    for (const ShadowRequest& request : admitted)
    {
        if (!stays(request))
        {
            ShadowGrant& grant = next[request.key].grant;
            grant.count        = request.count;
            grant.size         = request.size;
            fits               = fits && place(grant, used);
        }
    }
    if (!fits)
    {
        std::fill(used.begin(), used.end(), uint8_t{0});
        for (const ShadowRequest& request : admitted)
        {
            ShadowGrant& grant = next[request.key].grant;
            grant.count        = request.count;
            grant.size         = request.size;
            const bool placed  = place(grant, used);
            IG_CORE_ASSERT(placed, "ShadowAtlas: tiles that fit by area were not placed");
        }
    }

    for (auto& [key, entry] : next)
    {
        entry.placed = false;
    }
    for (const ShadowRequest& request : admitted)
    {
        next[request.key].placed = true;
    }
    m_entries = std::move(next);
}

const ShadowGrant* ShadowAtlas::find(uint64_t key) const
{
    const auto it = m_entries.find(key);
    return it != m_entries.end() && it->second.placed ? &it->second.grant : nullptr;
}

} // namespace Ignis
