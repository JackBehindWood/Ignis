#pragma once

#include "Ignis/Math/MeshVertex.h"

namespace Ignis
{

using PrimitiveVertex = MeshVertex;

enum class PrimitiveShape : uint8_t
{
    Triangle,
    Plane,
    Cube,
    Circle,
    Sphere,
    Pyramid,
};

struct PrimitiveGeometry
{
    Vector<PrimitiveVertex> vertices;
    Vector<uint32_t>        indices;
    float                   bounds_radius = 0.0f;
};

// Unit-sized geometry around the origin. Flat shapes have a front (+Z) and a back.
PrimitiveGeometry make_primitive(PrimitiveShape shape);
// The sphere at a chosen density, for one that is looked at closely.
PrimitiveGeometry make_sphere(int rings, int segments);

} // namespace Ignis
