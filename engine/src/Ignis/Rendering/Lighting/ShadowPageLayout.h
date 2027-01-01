#pragma once

#include "Ignis/Math/Math.h"

namespace Ignis
{

// Shadow maps drawn in pages into a pool. Sizes repeated in shaders/include/ShadowPages.hlsl.
inline constexpr uint32_t k_vsm_page_texels   = 128;
inline constexpr uint32_t k_vsm_sun_levels    = 10;
inline constexpr uint32_t k_vsm_sun_base      = 10;
inline constexpr uint32_t k_vsm_local_first   = 11;
inline constexpr uint32_t k_vsm_local_maps    = 64;
inline constexpr uint32_t k_vsm_slots         = k_vsm_local_first + k_vsm_local_maps;
inline constexpr uint32_t k_vsm_sun_pages     = 64;
inline constexpr uint32_t k_vsm_base_pages    = 8;
inline constexpr uint32_t k_vsm_local_pages   = 32;
inline constexpr uint32_t k_vsm_local_mips    = 6;
inline constexpr uint32_t k_vsm_local_entries = 1365;
inline constexpr uint32_t k_vsm_entries = k_vsm_sun_levels * k_vsm_sun_pages * k_vsm_sun_pages +
                                          k_vsm_base_pages * k_vsm_base_pages + k_vsm_local_maps * k_vsm_local_entries;
inline constexpr uint32_t k_vsm_mask_words = k_vsm_sun_levels * 128 + 8 + k_vsm_local_maps * 63;
inline constexpr uint32_t k_vsm_max_pairs  = 1u << 20;
inline constexpr float    k_vsm_level0     = 8.0f; // width of the finest sun level, in metres
inline constexpr uint32_t k_vsm_header     = 8;    // words before the map slot of each shadow view
inline constexpr uint32_t k_vsm_counts     = 144;

struct GPUVirtualMap
{
    Math::Mat4f view_projection;
    int32_t     window[2]    = {};
    uint32_t    active       = 0;
    uint32_t    generation   = 0;
    float       texel_size   = 0.0f;
    float       radius_scale = 0.0f;
    float       near_w       = 0.0f;
    uint32_t    perspective  = 0;
};
static_assert(sizeof(GPUVirtualMap) == 96);

struct GPUPhysicalPage
{
    uint32_t owner;
    int32_t  x, y;
    uint32_t used;
    uint32_t dirty;
    uint32_t generation;
    uint32_t drawn;
};

// Levels needed for the finest window to double until it is twice the shadow distance wide.
inline uint32_t vsm_sun_level_count(float shadow_distance)
{
    uint32_t count = 1;
    for (float width = k_vsm_level0; count < k_vsm_sun_levels && width < 2.0f * shadow_distance; width *= 2.0f)
    {
        ++count;
    }
    return count;
}

} // namespace Ignis
