#pragma once

#include "Ignis/Math/MathUtils.h"
#include "Ignis/Rendering/GRI/GRIResource.h"

namespace Ignis
{

inline constexpr uint32_t k_max_reflection_probes = 32;

struct ProbeCapture
{
    Math::Vec3f position;
    uint64_t    scene_hash = 0; // of what it saw, to tell when it is out of date
};

// What a bake left: one cube per probe, found by its key. Never changed once a scene holds it.
struct ProbeCubes : RefCounted
{
    GRITexture2DPtr                  cubes; // a cube array
    UnorderedMap<uint64_t, uint32_t> index;
    Vector<ProbeCapture>             captures; // by cube
};

} // namespace Ignis
