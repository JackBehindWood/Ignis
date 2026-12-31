#include "igpch.h"
#include "VirtualShadowMaps.h"
#include "Ignis/Rendering/Lighting/ShadowCache.h"
#include "Ignis/Math/Math.h"

namespace Ignis
{

namespace
{

constexpr uint32_t k_max_changed = 512;
constexpr float    k_pull_back   = 100.0f;

struct SunMap
{
    GPUVirtualMap map;
    uint64_t      hash;
};

// An orthographic map `width` across with `pages` pages each way, its corner on a page boundary.
SunMap sun_map(const Math::Mat4f& light, const Math::Vec3f& direction, const Math::Vec3f& centre, float width,
               uint32_t pages)
{
    const float page  = width / static_cast<float>(pages);
    const float depth = Math::max(width, 2.0f * k_pull_back);
    // Page rows grow downwards, so they count along -y.
    const int32_t x = static_cast<int32_t>(Math::floor(centre.x / page)) - static_cast<int32_t>(pages / 2);
    const int32_t y = static_cast<int32_t>(Math::floor(-centre.y / page)) - static_cast<int32_t>(pages / 2);
    // Depths already cached stay true until the range moves, which it does in steps.
    const float z = Math::floor(centre.z / depth) * depth;

    const float left = static_cast<float>(x) * page;
    const float top  = -static_cast<float>(y) * page;

    SunMap result{};
    result.map.view_projection =
        Math::ortho(left, left + width, top - width, top, z - depth - k_pull_back, z + 2.0f * depth) * light;
    result.map.window[0]    = x;
    result.map.window[1]    = y;
    result.map.active       = 1;
    result.map.texel_size   = width / static_cast<float>(pages * k_vsm_page_texels);
    result.map.radius_scale = 1.0f / width;

    ShadowHash hash;
    hash.add(direction);
    hash.add(width);
    hash.add(z);
    result.hash = hash.value();
    return result;
}

} // namespace

void VirtualShadowMaps::place(uint32_t slot, GPUVirtualMap map, uint64_t hash)
{
    Slot& held = m_slots[slot];
    if (held.hash != hash)
    {
        held.hash = hash;
        ++held.generation;
    }
    map.generation     = held.generation;
    m_frame.maps[slot] = map;
}

uint32_t VirtualShadowMaps::local_slot(uint64_t key)
{
    uint32_t free = ~0u;
    for (uint32_t i = k_vsm_local_first; i < k_vsm_slots; ++i)
    {
        if (m_slots[i].key == key)
        {
            return i;
        }
        if (free == ~0u && m_slots[i].key == 0)
        {
            free = i;
        }
    }
    if (free != ~0u)
    {
        m_slots[free].key  = key;
        m_slots[free].hash = 0;
    }
    return free;
}

const VirtualShadowMaps::Frame& VirtualShadowMaps::update(const CameraData& camera, float shadow_distance,
                                                          const Math::Vec3f*        sun_direction,
                                                          const Vector<ShadowView>& views, const RenderScene& scene,
                                                          uint64_t revision, uint32_t pool_across, uint32_t pool_down,
                                                          float pixel_size)
{
    m_frame.maps.assign(k_vsm_slots, GPUVirtualMap{});
    m_frame.header.assign(k_vsm_header + k_shadow_cascades + k_vsm_local_maps, ~0u);
    m_frame.changed.clear();
    m_frame.all_dirty = scene.table_id == 0 || scene.table_id != m_table_id || revision != m_revision ||
                        m_seen_version < scene.changes_since;

    if (!m_frame.all_dirty)
    {
        for (const SceneChange& change : scene.changes)
        {
            if (change.version <= m_seen_version)
            {
                continue;
            }
            for (const CullProxy& sphere : {change.before, change.after})
            {
                if (sphere.world_radius >= 0.0f)
                {
                    m_frame.changed.push_back(sphere);
                }
            }
        }
        if (m_frame.changed.size() > k_max_changed)
        {
            m_frame.changed.clear();
            m_frame.all_dirty = true;
        }
    }
    m_table_id     = scene.table_id;
    m_revision     = revision;
    m_seen_version = scene.table_version;

    uint32_t levels = 0;
    if (sun_direction)
    {
        const Math::Vec3f up     = Math::abs(sun_direction->y) < 0.99f ? Math::Vec3f{0, 1, 0} : Math::Vec3f{1, 0, 0};
        const Math::Mat4f light  = Math::look_at(Math::Vec3f{}, *sun_direction, up);
        const Math::Vec4f seen   = light * Math::Vec4f(camera.position.x, camera.position.y, camera.position.z, 1.0f);
        const Math::Vec3f centre = {seen.x, seen.y, seen.z};

        levels = vsm_sun_level_count(shadow_distance);
        for (uint32_t i = 0; i < levels; ++i)
        {
            const SunMap level =
                sun_map(light, *sun_direction, centre, k_vsm_level0 * static_cast<float>(1u << i), k_vsm_sun_pages);
            place(i, level.map, level.hash);
        }
        const SunMap base = sun_map(light, *sun_direction, centre, 2.0f * shadow_distance, k_vsm_base_pages);
        place(k_vsm_sun_base, base.map, base.hash);
    }

    for (uint32_t i = k_vsm_local_first; i < k_vsm_slots; ++i)
    {
        const bool kept = std::any_of(views.begin(), views.end(), [&](const ShadowView& view)
                                      { return !view.cascade && view.key == m_slots[i].key; });
        if (!kept)
        {
            m_slots[i].key = 0;
        }
    }
    for (const ShadowView& view : views)
    {
        if (view.cascade)
        {
            continue;
        }
        const uint32_t slot = local_slot(view.key);
        if (slot == ~0u)
        {
            continue;
        }
        GPUVirtualMap map{};
        map.view_projection = view.view_projection;
        map.active          = 1;
        map.texel_size      = view.texel_at_one / static_cast<float>(k_vsm_local_pages * k_vsm_page_texels);
        map.radius_scale    = 1.0f / view.texel_at_one;
        map.near_w          = view.near_z;
        map.perspective     = 1;

        ShadowHash hash;
        hash.add(view.view_projection);
        hash.add(view.key);
        place(slot, map, hash.value());
        m_frame.header[k_vsm_header + view.index] = slot;
    }

    m_frame.header[0] = 1;
    m_frame.header[1] = levels;
    m_frame.header[2] = pool_across;
    m_frame.header[3] = pool_down;
    m_frame.header[4] = std::bit_cast<uint32_t>(pixel_size);
    return m_frame;
}

} // namespace Ignis
