#pragma once

#include "Ignis/Rendering/GRI/GRIResource.h"

namespace Ignis
{

inline constexpr uint32_t k_max_reflection_probes = 32;

// What a bake left: one cube per probe, found by its key. Never changed once a scene holds it.
struct ProbeCubes : RefCounted
{
    GRITexture2DPtr                  cubes; // a cube array
    UnorderedMap<uint64_t, uint32_t> index;
};

} // namespace Ignis
