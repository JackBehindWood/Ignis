#include "edpch.h"
#include "Assets/Browser/BrowserState.h"
#include <fstream>
#include <yaml-cpp/yaml.h>

namespace Ignis
{

BrowserState load_browser_state(const Path& file, const Path& assets_root)
{
    BrowserState state;
    if (!Filesystem::exists(file))
    {
        return state;
    }
    try
    {
        const YAML::Node node = YAML::LoadFile(file.string());
        state.grid_view       = node["grid_view"].as<bool>(true);
        for (const auto& favorite : node["favorites"])
        {
            state.favorites.push_back(assets_root / favorite.as<std::string>());
        }
        for (const auto& entry : node["tags"])
        {
            const Path path = assets_root / entry.first.as<std::string>();
            for (const auto& tag : entry.second)
            {
                state.tags[path.string()].push_back(tag.as<std::string>());
            }
        }
    }
    catch (const YAML::Exception& error)
    {
        IG_WARN("Could not read '{}': {}", file.string(), error.what());
        return {};
    }
    return state;
}

void save_browser_state(const Path& file, const Path& assets_root, const BrowserState& state)
{
    const auto relative = [&](const Path& path) { return path.lexically_relative(assets_root).string(); };

    YAML::Node node;
    node["grid_view"] = state.grid_view;
    for (const Path& favorite : state.favorites)
    {
        node["favorites"].push_back(relative(favorite));
    }
    for (const auto& [path, tags] : state.tags)
    {
        for (const String& tag : tags)
        {
            node["tags"][relative(path)].push_back(tag);
        }
    }

    std::error_code ec;
    Filesystem::create_directories(file.parent_path(), ec);
    std::ofstream out(file);
    out << node;
    if (!out)
    {
        IG_WARN("Could not write '{}'", file.string());
    }
}

void follow_move(BrowserState& state, const Path& from, const Path& to)
{
    const auto moved = [&](const Path& path) -> Optional<Path>
    {
        const Path rest = path.lexically_relative(from);
        if (rest.empty() || *rest.begin() == "..")
        {
            return NullOpt;
        }
        return rest == "." ? to : to / rest;
    };

    for (Path& favorite : state.favorites)
    {
        if (const auto target = moved(favorite))
        {
            favorite = *target;
        }
    }
    UnorderedMap<String, Vector<String>> tags;
    for (auto& [path, list] : state.tags)
    {
        const auto target                      = moved(path);
        tags[target ? target->string() : path] = std::move(list);
    }
    state.tags = std::move(tags);
}

} // namespace Ignis
