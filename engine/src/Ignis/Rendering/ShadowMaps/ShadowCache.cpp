#include "igpch.h"
#include "ShadowCache.h"

namespace Ignis
{

bool ShadowCache::holds(const ShadowView& view, uint64_t hash) const
{
    return std::any_of(m_tiles.begin(), m_tiles.end(),
                       [&](const Tile& t)
                       {
                           return t.cascade == view.cascade && t.x == view.x && t.y == view.y && t.size == view.size &&
                                  t.hash == hash;
                       });
}

void ShadowCache::store(const ShadowView& view, uint64_t hash)
{
    std::erase_if(m_tiles,
                  [&](const Tile& t)
                  {
                      return t.cascade == view.cascade && t.x < view.x + view.size && view.x < t.x + t.size &&
                             t.y < view.y + view.size && view.y < t.y + t.size;
                  });
    m_tiles.push_back({view.x, view.y, view.size, view.cascade, hash});
}

} // namespace Ignis
