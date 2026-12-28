#pragma once

#include <Ignis.h>

namespace Ignis
{

// What a project file stores for its startup scene: the path from the project root, empty for none.
// Nothing for a scene outside the project.
Optional<String> startup_scene_entry(const Path& root, const Path& scene);

} // namespace Ignis
