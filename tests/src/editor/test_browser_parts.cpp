#include <doctest/doctest.h>

#include <Ignis.h>

#include "Assets/Browser/BrowserParts.h"
#include "../support/gpu.h"
#include <fstream>

using namespace Ignis;

TEST_CASE("browser: recent files are newest first, without repeats, at most ten")
{
    RecentFiles recent;
    for (int i = 0; i < 12; ++i)
    {
        recent.push(std::to_string(i));
    }
    recent.push("5");

    REQUIRE(recent.paths().size() == RecentFiles::k_capacity);
    CHECK(recent.paths()[0] == Path("5"));
    CHECK(recent.paths()[1] == Path("11"));
    CHECK(std::ranges::count(recent.paths(), Path("5")) == 1);
}

TEST_CASE("browser: a recent file can be taken out, or all of them")
{
    RecentFiles recent;
    recent.push("a");
    recent.push("b");

    recent.remove("a");
    REQUIRE(recent.paths().size() == 1);
    CHECK(recent.paths()[0] == Path("b"));
    recent.clear();
    CHECK(recent.paths().empty());
}

TEST_CASE("browser: a reload ends when its work is done, or when none ever starts")
{
    ReloadProgress reload;
    reload.start();
    CHECK(reload.running());
    CHECK_FALSE(reload.tick(4));
    CHECK(reload.fraction(1) == doctest::Approx(0.75f));
    CHECK(reload.tick(0));
    CHECK_FALSE(reload.running());

    reload.start();
    CHECK(reload.fraction(0) == 0.0f);
    CHECK_FALSE(reload.tick(0));
    CHECK_FALSE(reload.tick(0));
    CHECK(reload.tick(0));
}

TEST_CASE("browser: the tree lists folders first and knows the open path")
{
    const Path root = IgnisTests::make_temp_dir("browser_tree");
    Filesystem::create_directories(root / "b" / "c");
    Filesystem::create_directory(root / "a");
    std::ofstream(root / "0.txt") << "x";

    Vector<String> names;
    for (const TreeItem& item : list_directory(root))
    {
        names.push_back(item.path.filename().string());
    }
    CHECK(names == Vector<String>{"a", "b", "0.txt"});

    CHECK(is_on_path(root / "b", root / "b" / "c", root));
    CHECK(is_on_path(root / "b" / "c", root / "b" / "c", root));
    CHECK_FALSE(is_on_path(root / "a", root / "b" / "c", root));
    CHECK_FALSE(is_on_path(root, root / "b", root));
}

TEST_CASE("browser: going up stops at the asset root")
{
    CHECK(parent_folder("r/a/b", "r") == Path("r/a"));
    CHECK(parent_folder("r/a", "r") == Path("r"));
    CHECK_FALSE(parent_folder("r", "r"));
    CHECK_FALSE(parent_folder("", "r"));
}
