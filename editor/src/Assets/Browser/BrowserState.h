#pragma once

#include <Ignis/Foundation/Foundation.h>

namespace Ignis
{

// What the asset browser keeps with a project.
struct BrowserState
{
    bool                                 grid_view = true;
    Vector<Path>                         favorites;
    UnorderedMap<String, Vector<String>> tags; // by path

    bool operator==(const BrowserState&) const = default;
};

// A missing or broken file gives the defaults. Paths are stored relative to `assets_root`.
BrowserState load_browser_state(const Path& file, const Path& assets_root);
void         save_browser_state(const Path& file, const Path& assets_root, const BrowserState& state);

// Keeps favourites and tags on what was moved from `from` to `to`.
void follow_move(BrowserState& state, const Path& from, const Path& to);

} // namespace Ignis
