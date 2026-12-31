#pragma once

#include "ProbeCubes.h"
#include "ProbeVolumes.h"

namespace Ignis
{

struct ReflectionProbe
{
    uint64_t    key; // its entity, from frame to frame
    Math::Vec3f position;
    Math::Quatf rotation;
    Math::Vec3f half_extents;
    float       blend_distance;
    float       intensity;
    int32_t     priority;
    bool        box_projection;
};

struct ProbeVolumeBox
{
    Math::Vec3f position;
    Math::Quatf rotation;
    Math::Vec3f half_extents;
    float       spacing;
    bool        live;
    uint32_t    quality; // of the live update: low, high, ultra
};

// What a scene holds for Lux, carried in RenderScene::settings.
struct LuxScene
{
    Vector<ReflectionProbe>       probes; // highest priority first
    SharedPtr<const ProbeCubes>   probe_cubes;
    Vector<ProbeVolumeBox>        volume_boxes;
    SharedPtr<const ProbeVolumes> probe_volumes;
};

} // namespace Ignis
