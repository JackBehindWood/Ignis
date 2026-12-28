#pragma once

#include "Assets/AssetKind.h"
#include "Assets/Thumbnails/ThumbnailGenerator.h"

namespace Ignis
{

// One thumbnail per file, drawn by the generator of its kind.
class ThumbnailCache
{
public:
    void add_generator(AssetKind kind, UniquePtr<IThumbnailGenerator> generator);

    // Null until a thumbnail has been drawn.
    const Thumbnail* request(const Path& path, AssetKind kind);
    void             tick(ThumbnailRenderer& renderer);
    // Call after the renderer has flushed.
    void promote_queued();
    void invalidate(AssetID asset);
    void clear();

private:
    struct Entry
    {
        AssetKind       kind;
        ThumbnailStatus status;
        Thumbnail       next;
        Thumbnail       shown;
        bool            has_shown = false;
        bool            stale     = false; // reloaded while queued
    };

    static void show(Entry& entry);
    static void restart(Entry& entry);

    UniquePtr<IThumbnailGenerator> m_generators[static_cast<size_t>(AssetKind::Count)];
    UnorderedMap<Path, Entry>      m_entries;
};

} // namespace Ignis
