#include "edpch.h"
#include "Editing/StartupScene.h"

namespace Ignis
{

Optional<String> startup_scene_entry(const Path& root, const Path& scene)
{
    if (scene.empty())
    {
        return String{};
    }
    const String relative = scene.lexically_relative(root).generic_string();
    if (relative.empty() || relative.starts_with(".."))
    {
        return NullOpt;
    }
    return relative;
}

} // namespace Ignis
