#pragma once

#include "Scene.h"

namespace Ignis
{

// A scene's baked probes, kept beside its file as <scene>.igprobes. Both are called between or within frames, on the
// render thread.
void save_probe_bake(const Scene& scene, const Path& scene_path); // nothing baked leaves the file as it is
void load_probe_bake(Scene& scene, const Path& scene_path);       // no usable file leaves the scene without a bake

} // namespace Ignis
