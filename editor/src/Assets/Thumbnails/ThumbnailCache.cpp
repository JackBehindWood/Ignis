#include <Ignis.h>
#include "Assets/Thumbnails/ThumbnailCache.h"

namespace Ignis
{

void ThumbnailCache::add_generator(AssetKind kind, UniquePtr<IThumbnailGenerator> generator)
{
    m_generators[static_cast<size_t>(kind)] = std::move(generator);
}

const Thumbnail* ThumbnailCache::request(const Path& path, AssetKind kind)
{
    auto found = m_entries.find(path);
    if (found == m_entries.end())
    {
        const bool  drawable = static_cast<bool>(m_generators[static_cast<size_t>(kind)]);
        const Entry entry{.kind = kind, .status = drawable ? ThumbnailStatus::Waiting : ThumbnailStatus::Failed};
        found = m_entries.emplace(path, entry).first;
    }
    return found->second.has_shown ? &found->second.shown : nullptr;
}

void ThumbnailCache::tick(ThumbnailRenderer& renderer)
{
    for (auto& [path, entry] : m_entries)
    {
        if (entry.status != ThumbnailStatus::Waiting)
        {
            continue;
        }
        entry.status = m_generators[static_cast<size_t>(entry.kind)]->generate(path, entry.next, renderer);
        if (entry.status == ThumbnailStatus::Ready)
        {
            show(entry);
        }
        else if (entry.status == ThumbnailStatus::Failed)
        {
            entry.has_shown = false;
        }
    }
}

void ThumbnailCache::promote_queued()
{
    for (auto& [path, entry] : m_entries)
    {
        if (entry.status != ThumbnailStatus::Queued)
        {
            continue;
        }
        entry.status = ThumbnailStatus::Ready;
        show(entry);
        if (entry.stale)
        {
            restart(entry);
        }
    }
}

void ThumbnailCache::invalidate(AssetID asset)
{
    for (auto& [path, entry] : m_entries)
    {
        if (static_cast<uint64_t>(entry.next.asset) != static_cast<uint64_t>(asset))
        {
            continue;
        }
        // A queued draw still points into `next`.
        if (entry.status == ThumbnailStatus::Queued)
        {
            entry.stale = true;
        }
        else
        {
            restart(entry);
        }
    }
}

void ThumbnailCache::clear()
{
    m_entries.clear();
}

void ThumbnailCache::show(Entry& entry)
{
    entry.shown     = entry.next;
    entry.has_shown = true;
}

void ThumbnailCache::restart(Entry& entry)
{
    const AssetID asset = entry.next.asset;
    entry.next          = {};
    entry.next.asset    = asset;
    entry.status        = ThumbnailStatus::Waiting;
    entry.stale         = false;
}

} // namespace Ignis
