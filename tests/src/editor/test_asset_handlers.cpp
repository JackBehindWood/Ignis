#include <doctest/doctest.h>

#include <Ignis.h>

#include "Asset/Types/AssetKindRegistry.h"
#include "Menus/EditorMenus.h"

using namespace Ignis;

TEST_CASE("open and drop reach the handler of the asset's kind")
{
    AssetKindRegistry kinds;
    String            ran;
    kinds.of(AssetKind::Script).open           = [&](const Path& path) { ran += "open " + path.string(); };
    kinds.of(AssetKind::Mesh).drop_on_viewport = [&](const Path& path) { ran += " drop " + path.string(); };

    kinds.of(asset_kind_of("a.cpp", false)).open("a.cpp");
    kinds.of(asset_kind_of("b.obj", false)).drop_on_viewport("b.obj");
    CHECK(ran == "open a.cpp drop b.obj");
    CHECK_FALSE(kinds.of(AssetKind::Texture).open);
}

TEST_CASE("scripts have their own asset menu")
{
    MenuRegistry menus;
    register_editor_menus(menus);
    CHECK(menus.find(asset_kind_info(AssetKind::Script).menu));
}
