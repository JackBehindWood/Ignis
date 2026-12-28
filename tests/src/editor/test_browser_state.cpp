#include <doctest/doctest.h>

#include <Ignis.h>

#include "Assets/Browser/BrowserState.h"
#include "../support/gpu.h"
#include <fstream>

using namespace Ignis;

TEST_CASE("browser state: saved relative to the assets and loaded again")
{
    IgnisTests::init_log();
    const Path dir  = IgnisTests::make_temp_dir("browser_state");
    const Path file = dir / ".ignis" / "asset_browser.yaml";
    const Path root = dir / "assets";

    BrowserState state;
    state.grid_view                       = false;
    state.favorites                       = {root / "tex"};
    state.tags[(root / "a.png").string()] = {"hero", "wip"};
    save_browser_state(file, root, state);

    CHECK(load_browser_state(file, root) == state);
    const Path moved = dir / "elsewhere";
    CHECK(load_browser_state(file, moved).favorites == Vector<Path>{moved / "tex"});

    CHECK(load_browser_state(dir / "missing.yaml", root) == BrowserState{});
    std::ofstream(file) << "favorites: {[";
    CHECK(load_browser_state(file, root) == BrowserState{});
}

TEST_CASE("browser state: favourites and tags follow a move, also of a parent folder")
{
    BrowserState state;
    state.favorites       = {"r/dir/a", "r/dirt"};
    state.tags["r/dir/a"] = {"t"};
    state.tags["r/other"] = {"u"};

    follow_move(state, "r/dir", "r/new");
    CHECK(state.favorites == Vector<Path>{"r/new/a", "r/dirt"});
    CHECK(state.tags.count("r/new/a") == 1);
    CHECK(state.tags.count("r/dir/a") == 0);
    CHECK(state.tags.count("r/other") == 1);
}
