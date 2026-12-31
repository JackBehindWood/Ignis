#pragma once

#include "GRIResource.h"
#include "Ignis/Math/Math.h"

namespace Ignis
{

// Triangles that rays can hit: one mesh, or a whole scene of placed meshes.
class GRIAccelerationStructure : public GRIResource
{
public:
    GRIAccelerationStructure()
        : GRIResource(GRIResourceType::Unknown)
    {
    }
};
using GRIAccelerationStructurePtr = GRIResourcePtr<GRIAccelerationStructure>;

// Positions are three floats at the start of each vertex; indices are 32 bit.
struct GRIMeshGeometry
{
    GRIBuffer* vertex_buffer = nullptr;
    uint32_t   vertex_stride = 0;
    GRIBuffer* index_buffer  = nullptr;
    uint32_t   first_index   = 0;
    uint32_t   index_count   = 0;
    int32_t    base_vertex   = 0;
};

struct GRIRayInstance
{
    Math::Mat4f                 world;
    GRIAccelerationStructurePtr mesh;
    uint32_t                    id = 0; // reported by a hit
};

// What trace_rays reads and writes, one each per ray.
struct GRIRay
{
    Math::Vec3f origin;
    float       t_min = 0.0f;
    Math::Vec3f direction;
    float       t_max = 0.0f;
};

struct GRIRayHit
{
    float    t; // negative: nothing was hit
    uint32_t instance;
    uint32_t primitive;
    uint32_t front_face; // counter clockwise in the mesh's own space, so mirroring keeps it
    float    barycentric[2];
    float    padding[2];
};
static_assert(sizeof(GRIRay) == 32 && sizeof(GRIRayHit) == 32);

} // namespace Ignis
