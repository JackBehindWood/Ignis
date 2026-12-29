#include <Ignis.h>
#include "Assets/AssetKind.h"

#include <algorithm>

namespace Ignis
{

namespace
{

constexpr AssetKindInfo k_kinds[] = {{AssetKind::Other, "...", AssetType::None, "Asset/Other"},
                                     {AssetKind::Folder, "DIR", AssetType::None, "Asset/Folder"},
                                     {AssetKind::Texture, "TEX", AssetType::Texture2D, "Asset/Texture"},
                                     {AssetKind::Shader, "SHD", AssetType::Shader, "Asset/Shader"},
                                     {AssetKind::Mesh, "MSH", AssetType::Mesh, "Asset/Mesh"},
                                     {AssetKind::Material, "MAT", AssetType::Material, "Asset/Material"},
                                     {AssetKind::Scene, "SCN", AssetType::None, "Asset/Scene"},
                                     {AssetKind::Script, "SCR", AssetType::None, "Asset/Script"},
                                     {AssetKind::ColourLut, "LUT", AssetType::ColourLut, "Asset/Other"}};
static_assert(std::size(k_kinds) == static_cast<size_t>(AssetKind::Count));

constexpr Pair<StringView, AssetKind> k_extensions[] = {
    {".png", AssetKind::Texture},  {".jpg", AssetKind::Texture},    {".jpeg", AssetKind::Texture},
    {".tga", AssetKind::Texture},  {".bmp", AssetKind::Texture},    {".hlsl", AssetKind::Shader},
    {".glsl", AssetKind::Shader},  {".metal", AssetKind::Shader},   {".obj", AssetKind::Mesh},
    {".fbx", AssetKind::Mesh},     {".gltf", AssetKind::Mesh},      {".glb", AssetKind::Mesh},
    {".mat", AssetKind::Material}, {".igmat", AssetKind::Material}, {".igscene", AssetKind::Scene},
    {".h", AssetKind::Script},     {".cpp", AssetKind::Script},     {".cube", AssetKind::ColourLut}};

} // namespace

const AssetKindInfo& asset_kind_info(AssetKind kind)
{
    return k_kinds[static_cast<size_t>(kind)];
}

AssetKind asset_kind_of(const Path& path, bool is_dir)
{
    if (is_dir)
    {
        return AssetKind::Folder;
    }
    String extension = path.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    for (const auto& [known, kind] : k_extensions)
    {
        if (extension == known)
        {
            return kind;
        }
    }
    return AssetKind::Other;
}

AssetKind asset_kind_for(AssetType type)
{
    for (const AssetKindInfo& info : k_kinds)
    {
        if (type != AssetType::None && info.asset_type == type)
        {
            return info.kind;
        }
    }
    return AssetKind::Other;
}

} // namespace Ignis
