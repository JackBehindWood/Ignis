#include <doctest/doctest.h>

#include <Ignis.h>

#include "Assets/Browser/AssetDrag.h"
#include "../support/gpu.h"

using namespace Ignis;

TEST_CASE("asset drag: payload holds relative paths, kinds and at most eight items")
{
    const Path root = IgnisTests::make_temp_dir("asset_drag");
    Filesystem::create_directory(root / "folder");

    Vector<Path> paths = {root / "folder", root / "a.PNG", root / "sub" / "b.glb"};
    for (int i = 0; i < 10; ++i)
    {
        paths.push_back(root / (std::to_string(i) + ".igmat"));
    }
    const AssetDragPayload payload = build_drag_payload(root, paths);

    REQUIRE(payload.count == AssetDragPayload::k_max_items);
    CHECK(payload.items[0].kind == AssetKind::Folder);
    CHECK(String(payload.items[1].rel_path) == "a.PNG");
    CHECK(String(payload.items[1].extension) == ".PNG");
    CHECK(payload.items[1].kind == AssetKind::Texture);
    CHECK(String(payload.items[2].rel_path) == "sub/b.glb");

    const DragCounts counts = count_drag_kinds(payload);
    CHECK(counts.mesh == 1);
    CHECK(counts.texture == 1);
    CHECK(counts.material == 5);
    CHECK(counts.other == 1);
}

TEST_CASE("asset drag: a drop leaves out what is already there and folders dropped into themselves")
{
    const Path root = IgnisTests::make_temp_dir("asset_drop");
    Filesystem::create_directories(root / "a" / "b");
    Filesystem::create_directory(root / "c");

    const AssetDragPayload payload = build_drag_payload(root, {root / "a", root / "c" / "f.png", root / "g.png"});

    CHECK(drop_sources(payload, root, root / "a") == Vector<Path>{root / "c" / "f.png", root / "g.png"});
    CHECK(drop_sources(payload, root, root / "a" / "b") == Vector<Path>{root / "c" / "f.png", root / "g.png"});
    CHECK(drop_sources(payload, root, root / "c") == Vector<Path>{root / "a", root / "g.png"});
    CHECK(drop_sources(payload, root, root) == Vector<Path>{root / "c" / "f.png"});
}
