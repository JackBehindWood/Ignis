#pragma once

#include "Scene.h"

namespace Ignis
{

// A scene's baked probes, cooked into the project cache. Both are called between or within frames, on the render
// thread. The cache can be thrown away: the editor bakes what is missing.
Path probe_bake_path(const Path& scene_path);
Path volume_bake_path(const Path& scene_path);
void save_probe_bake(const Scene& scene, const Path& scene_path); // nothing baked leaves the file as it is
void load_probe_bake(Scene& scene, const Path& scene_path);       // no usable file leaves the scene without a bake

} // namespace Ignis
