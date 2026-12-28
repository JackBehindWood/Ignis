#include <doctest/doctest.h>

#include "Assets/Browser/AssetSelection.h"

using namespace Ignis;

namespace
{
Vector<AssetDirectoryModel::Entry> entries(std::initializer_list<const char*> names)
{
    Vector<AssetDirectoryModel::Entry> out;
    for (const char* name : names)
    {
        out.push_back({Path(name), false, name});
    }
    return out;
}
} // namespace

TEST_CASE("asset selection: single, toggle and range")
{
    const auto     list = entries({"a", "b", "c", "d"});
    AssetSelection selection;

    selection.select_single(2, list);
    CHECK(selection.paths() == Vector<Path>{"c"});
    CHECK(selection.anchor() == 2);

    selection.toggle("a");
    CHECK(selection.paths() == Vector<Path>{"c", "a"});
    selection.toggle("c");
    CHECK(selection.paths() == Vector<Path>{"a"});
    CHECK(selection.anchor() == 2);

    selection.select_range(2, 0, list);
    CHECK(selection.paths() == Vector<Path>{"a", "b", "c"});
    selection.select_range(2, 9, list);
    CHECK(selection.paths() == Vector<Path>{"c", "d"});
    CHECK(selection.anchor() == 2);
}

TEST_CASE("asset selection: picking outside the list and pruning")
{
    AssetSelection selection;
    selection.select_single(1, entries({"a", "b"}));

    selection.set("x");
    CHECK(selection.anchor() == 1);
    selection.pick("y");
    CHECK(selection.anchor() == -1);
    CHECK(selection.paths() == Vector<Path>{"y"});

    selection.select_single(0, entries({"a", "b"}));
    selection.toggle("b");
    selection.prune(entries({"b"}));
    CHECK(selection.paths() == Vector<Path>{"b"});
    CHECK(selection.anchor() == 0);
    selection.prune(entries({}));
    CHECK(selection.empty());
    CHECK(selection.anchor() == -1);
}

TEST_CASE("asset selection: keyboard navigation")
{
    using enum NavRequest;
    CHECK_FALSE(nav_target(Right, 0, 0, 3, true));
    CHECK(nav_target(Right, -1, 7, 3, true) == 0);
    CHECK(nav_target(Down, 9, 7, 3, true) == 0);
    CHECK(nav_target(Right, 6, 7, 3, true) == 6);
    CHECK(nav_target(Left, 0, 7, 3, true) == 0);
    CHECK(nav_target(Down, 2, 7, 3, true) == 5);
    CHECK(nav_target(Down, 5, 7, 3, true) == 6);
    CHECK(nav_target(Up, 4, 7, 3, true) == 1);
    CHECK(nav_target(Down, 2, 7, 3, false) == 3);
    CHECK_FALSE(nav_target(Right, 2, 7, 3, false));
    CHECK_FALSE(nav_target(Activate, 2, 7, 3, true));
    CHECK_FALSE(nav_target(None, 2, 7, 3, true));
}

TEST_CASE("asset selection: select all and range requests from the widget")
{
    const auto     list = entries({"a", "b", "c"});
    AssetSelection selection;

    selection.select_all(list);
    CHECK(selection.paths() == Vector<Path>{"a", "b", "c"});

    selection.set_range(1, 0, false, list);
    CHECK(selection.paths() == Vector<Path>{"c"});
    selection.set_range(2, 0, true, list);
    CHECK(selection.paths() == Vector<Path>{"c", "a", "b"});
    CHECK(selection.anchor() == 0);
}

TEST_CASE("asset selection: the grid has as many columns as its own width fits")
{
    CHECK(grid_columns(500.0f, 88.0f, 8.0f) == 5);
    CHECK(grid_columns(95.0f, 88.0f, 8.0f) == 1);
    CHECK(grid_columns(0.0f, 88.0f, 8.0f) == 1);
}

TEST_CASE("asset selection: finding the entry to scroll to")
{
    const AssetSelection::Entries entries = {{.path = "/a"}, {.path = "/b"}};
    CHECK(entry_index(entries, "/b") == 1);
    CHECK_FALSE(entry_index(entries, "/c"));
    CHECK_FALSE(entry_index(entries, ""));
}
