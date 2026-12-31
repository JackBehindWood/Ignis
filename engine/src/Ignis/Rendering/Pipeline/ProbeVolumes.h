#pragma once

#include "Ignis/Math/MathUtils.h"
#include "Ignis/Rendering/GRI/GRIResource.h"

namespace Ignis
{

inline constexpr uint32_t k_max_probe_volumes = 8;
inline constexpr uint32_t k_max_volume_probes = 4096;
// float4s a probe: its state and how far it was moved, 6x6 irradiance, then 14x14 distance moments two to a float4. As
// VolumeSample.hlsl.
inline constexpr uint32_t k_volume_probe_stride = 135;

// As the shaders read it.
struct GPUProbeVolume
{
    Math::Vec4f position;
    Math::Vec4f rotation;
    Math::Vec4f half;
    uint32_t    counts[3];
    uint32_t    first_probe;
};

// What a bake left. Never changed once a scene holds it.
struct ProbeVolumes : RefCounted
{
    GRIBufferPtr           data;
    Vector<GPUProbeVolume> volumes;
    uint32_t               probes     = 0;
    uint64_t               scene_hash = 0; // of what it saw, to tell when it is out of date
};

} // namespace Ignis
