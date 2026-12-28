#include <doctest/doctest.h>

#include <Ignis.h>

#include "Assets/Browser/AssetFileCommands.h"
#include "Assets/Browser/AssetFilter.h"
#include "../support/gpu.h"
#include <fstream>

using namespace Ignis;

namespace
{
struct DiskFiles : IAssetFiles
{
    bool move(const Path& from, const Path& to, std::error_code& ec) override
    {
        Filesystem::rename(from, to, ec);
        return !ec;
    }
    void changed() override
    {
    }
    Path trash_dir() const override
    {
        return {};
    }
};
} // namespace

TEST_CASE("asset filter: chosen kinds and folders pass, nothing chosen passes all")
{
    AssetFilter filter;
    CHECK(filter.passes(AssetKind::Mesh));

    filter.toggle(AssetKind::Mesh);
    filter.toggle(AssetKind::Texture);
    CHECK(filter.passes(AssetKind::Mesh));
    CHECK(filter.passes(AssetKind::Texture));
    CHECK(filter.passes(AssetKind::Folder));
    CHECK_FALSE(filter.passes(AssetKind::Scene));

    filter.toggle(AssetKind::Mesh);
    filter.toggle(AssetKind::Texture);
    CHECK(filter.passes(AssetKind::Scene));
}

TEST_CASE("duplicate: takes the next free name and undoes")
{
    const Path root = IgnisTests::make_temp_dir("asset_duplicate");
    std::ofstream(root / "a.png") << "a";
    std::ofstream(root / "a 1.png") << "b";
    Filesystem::create_directory(root / "dir");
    std::ofstream(root / "dir" / "x") << "x";

    CHECK(unique_path(root / "new.png") == root / "new.png");
    CHECK(unique_path(root / "a.png") == root / "a 2.png");

    DiskFiles         files;
    CommandDispatcher dispatcher;
    dispatcher.commit(create_unique<DuplicateAssetsCmd>(files, Vector<Path>{root / "a.png", root / "dir"}));
    CHECK(Filesystem::exists(root / "a 2.png"));
    CHECK(Filesystem::exists(root / "dir 1" / "x"));
    dispatcher.undo();
    CHECK_FALSE(Filesystem::exists(root / "a 2.png"));
    CHECK_FALSE(Filesystem::exists(root / "dir 1"));
    CHECK(Filesystem::exists(root / "a.png"));
}
