#pragma once

#include "Scene.h"

namespace Ignis
{

// Of everything a probe can see: meshes, materials, lights, sky and fog. The same scene gives the same hash after a
// save and load. Costs a serialisation of those, so call it after edits, not every frame.
uint64_t capture_hash(const Scene& scene);

} // namespace Ignis
