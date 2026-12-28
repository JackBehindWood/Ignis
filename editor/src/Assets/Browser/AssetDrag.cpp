#include "edpch.h"
#include "Assets/Browser/AssetDrag.h"

namespace Ignis
{

AssetDragPayload build_drag_payload(const Path& root, const Vector<Path>& paths)
{
    AssetDragPayload payload{};
    for (const Path& path : paths)
    {
        if (payload.count >= AssetDragPayload::k_max_items)
        {
            break;
        }
        std::error_code ec;
        Path            rel = Filesystem::relative(path, root, ec);
        if (ec)
        {
            rel = path;
        }
        const String rel_str = rel.string();
        const String ext     = path.extension().string();

        auto& item = payload.items[payload.count++];
        IG_ASSERT(rel_str.size() < sizeof(item.rel_path), "Asset path exceeds payload buffer");
        std::strncpy(item.rel_path, rel_str.c_str(), sizeof(item.rel_path) - 1);
        std::strncpy(item.extension, ext.c_str(), sizeof(item.extension) - 1);
        item.kind = asset_kind_of(path, Filesystem::is_directory(path));
    }
    return payload;
}

DragCounts count_drag_kinds(const AssetDragPayload& payload)
{
    DragCounts counts;
    for (uint32_t i = 0; i < payload.count; ++i)
    {
        switch (payload.items[i].kind)
        {
            case AssetKind::Mesh:
                ++counts.mesh;
                break;
            case AssetKind::Texture:
                ++counts.texture;
                break;
            case AssetKind::Material:
                ++counts.material;
                break;
            default:
                ++counts.other;
                break;
        }
    }
    return counts;
}

bool is_within(const Path& path, const Path& folder)
{
    if (path == folder)
    {
        return true;
    }
    std::error_code ec;
    const Path      rel = Filesystem::relative(path, folder, ec);
    if (ec)
    {
        return true;
    }
    const auto first = rel.begin();
    return first != rel.end() && first->string() != "..";
}

Vector<Path> drop_sources(const AssetDragPayload& payload, const Path& root, const Path& destination)
{
    Vector<Path> sources;
    sources.reserve(payload.count);
    for (uint32_t i = 0; i < payload.count; ++i)
    {
        const Path source = root / payload.items[i].rel_path;
        if (source.parent_path() != destination && !is_within(destination, source))
        {
            sources.push_back(source);
        }
    }
    return sources;
}

} // namespace Ignis
