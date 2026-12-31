#include "igpch.h"
#include "ShadowCache.h"

namespace Ignis
{

bool ShadowCache::holds(const ShadowView& view, uint64_t hash, const RenderScene& scene)
{
    const auto tile = std::find_if(m_tiles.begin(), m_tiles.end(),
                                   [&](const Tile& t)
                                   {
                                       return t.cascade == view.cascade && t.x == view.x && t.y == view.y &&
                                              t.size == view.size && t.hash == hash;
                                   });
    if (tile == m_tiles.end() || tile->version < scene.changes_since)
    {
        return false;
    }
    const auto reaches = [&](const CullProxy& sphere)
    { return sphere.world_radius >= 0.0f && casts_into(view, sphere.world_center, sphere.world_radius); };
    for (auto change = scene.changes.rbegin(); change != scene.changes.rend() && change->version > tile->version;
         ++change)
    {
        if (reaches(change->before) || reaches(change->after))
        {
            return false;
        }
    }
    tile->version = scene.table_version;
    return true;
}

void ShadowCache::store(const ShadowView& view, uint64_t hash, uint64_t version)
{
    std::erase_if(m_tiles,
                  [&](const Tile& t)
                  {
                      return t.cascade == view.cascade && t.x < view.x + view.size && view.x < t.x + t.size &&
                             t.y < view.y + view.size && view.y < t.y + t.size;
                  });
    m_tiles.push_back({view.x, view.y, view.size, view.cascade, hash, version});
}

} // namespace Ignis
