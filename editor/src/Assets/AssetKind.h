#pragma once

#include <Ignis/Asset/Asset.h>

namespace Ignis
{

// What the editor treats a file as.
enum class AssetKind : uint8_t
{
    Other,
    Folder,
    Texture,
    Shader,
    Mesh,
    Material,
    Scene,
    Script,
    ColourLut,
    Count
};

struct AssetKindInfo
{
    AssetKind   kind;
    const char* label;
    AssetType   asset_type;
    const char* menu; // the context menu entries only this kind has
};

const AssetKindInfo& asset_kind_info(AssetKind kind);
AssetKind            asset_kind_of(const Path& path, bool is_dir);
AssetKind            asset_kind_for(AssetType type);

} // namespace Ignis
