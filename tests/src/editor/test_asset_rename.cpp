#include <doctest/doctest.h>

#include <Ignis.h>

#include "Assets/Browser/AssetRename.h"
#include "../support/gpu.h"
#include <fstream>

using namespace Ignis;
using Kind = RenameOutcome::Kind;

namespace
{
void type(AssetRename& rename, const char* text)
{
    std::snprintf(rename.buffer(), AssetRename::k_buffer_size, "%s", text);
}
} // namespace

TEST_CASE("asset rename: a new name moves the file, an empty or unchanged one does not")
{
    AssetRename rename;
    CHECK(rename.commit().kind == Kind::None);

    rename.begin("dir/a.txt", "a.txt");
    CHECK(rename.is_renaming("dir/a.txt"));
    CHECK(String(rename.buffer()) == "a.txt");
    CHECK(rename.commit().kind == Kind::None);
    CHECK_FALSE(rename.is_renaming("dir/a.txt"));

    rename.begin("dir/a.txt", "a.txt");
    type(rename, "");
    CHECK(rename.commit().kind == Kind::None);

    rename.begin("dir/a.txt", "a.txt");
    type(rename, "b.txt");
    const RenameOutcome moved = rename.commit();
    CHECK(moved.kind == Kind::Rename);
    CHECK(moved.path == Path("dir/a.txt"));
    CHECK(moved.target == Path("dir/b.txt"));
    CHECK(rename.commit().kind == Kind::None);
}

TEST_CASE("asset rename: a new script is named, not moved")
{
    AssetRename rename;
    rename.begin_script("dir/NewScript.h");
    CHECK(String(rename.buffer()) == "NewScript");
    CHECK(rename.take_focus());
    CHECK_FALSE(rename.take_focus());

    type(rename, "Player.h");
    const RenameOutcome named = rename.commit();
    CHECK(named.kind == Kind::FinishScript);
    CHECK(named.path == Path("dir/NewScript.h"));
    CHECK(named.name == "Player");
}

TEST_CASE("asset rename: leaving the folder names the new script as typed")
{
    AssetRename rename;
    rename.begin_script("dir/NewScript.h");
    CHECK(rename.leave_folder("dir").kind == Kind::None);
    CHECK(rename.is_renaming("dir/NewScript.h"));

    rename.cancel();
    const RenameOutcome left = rename.leave_folder("other");
    CHECK(left.kind == Kind::FinishScript);
    CHECK(left.name == "NewScript");
    CHECK(rename.leave_folder("other").kind == Kind::None);
}

TEST_CASE("asset rename: an existing name is refused, a change of case is not")
{
    IgnisTests::init_log();
    const Path root = IgnisTests::make_temp_dir("asset_rename_taken");
    std::ofstream(root / "a.txt") << "a";
    std::ofstream(root / "b.txt") << "b";

    AssetRename rename;
    rename.begin(root / "a.txt", "a.txt");
    type(rename, "b.txt");
    CHECK(rename.commit().kind == Kind::None);

    rename.begin(root / "a.txt", "a.txt");
    type(rename, "A.txt");
    CHECK(rename.commit().kind == Kind::Rename);
}
