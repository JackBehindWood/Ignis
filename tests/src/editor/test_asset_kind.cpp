#include <doctest/doctest.h>

#include <Ignis.h>

#include "Asset/Types/AssetKind.h"

using namespace Ignis;

TEST_CASE("an asset's kind comes from its extension, in any case")
{
    const Pair<const char*, AssetKind> expected[] = {
        {"a.png", AssetKind::Texture},  {"a.jpg", AssetKind::Texture},    {"a.JPEG", AssetKind::Texture},
        {"a.tga", AssetKind::Texture},  {"a.bmp", AssetKind::Texture},    {"a.hlsl", AssetKind::Shader},
        {"a.glsl", AssetKind::Shader},  {"a.metal", AssetKind::Shader},   {"a.obj", AssetKind::Mesh},
        {"a.fbx", AssetKind::Mesh},     {"a.gltf", AssetKind::Mesh},      {"a.GLB", AssetKind::Mesh},
        {"a.mat", AssetKind::Material}, {"a.igmat", AssetKind::Material}, {"a.igscene", AssetKind::Scene},
        {"a.h", AssetKind::Script},     {"a.cpp", AssetKind::Script},     {"a.txt", AssetKind::Other},
        {"noext", AssetKind::Other}};
    for (const auto& [file, kind] : expected)
    {
        CAPTURE(file);
        CHECK(asset_kind_of(file, false) == kind);
    }
    CHECK(asset_kind_of("textures.png", true) == AssetKind::Folder);
}

TEST_CASE("kinds and engine asset types agree")
{
    for (const AssetType type : {AssetType::Texture2D, AssetType::Shader, AssetType::Mesh, AssetType::Material})
    {
        CHECK(asset_kind_info(asset_kind_for(type)).asset_type == type);
    }
    CHECK(String(asset_kind_info(AssetKind::Mesh).label) == "MSH");
}
