#include "igpch.h"
#include "PrimitiveMeshes.h"
#include "Ignis/Math/Math.h"

namespace Ignis
{

namespace
{

constexpr PrimitiveVertex k_cube_verts[] = {
    {0.5f, -0.5f, -0.5f, 1, 0, 0, 0, 1},   {0.5f, 0.5f, -0.5f, 1, 0, 0, 0, 0},    {0.5f, 0.5f, 0.5f, 1, 0, 0, 1, 0},
    {0.5f, -0.5f, 0.5f, 1, 0, 0, 1, 1},    {-0.5f, -0.5f, 0.5f, -1, 0, 0, 0, 1},  {-0.5f, 0.5f, 0.5f, -1, 0, 0, 0, 0},
    {-0.5f, 0.5f, -0.5f, -1, 0, 0, 1, 0},  {-0.5f, -0.5f, -0.5f, -1, 0, 0, 1, 1}, {0.5f, 0.5f, 0.5f, 0, 1, 0, 0, 1},
    {0.5f, 0.5f, -0.5f, 0, 1, 0, 0, 0},    {-0.5f, 0.5f, -0.5f, 0, 1, 0, 1, 0},   {-0.5f, 0.5f, 0.5f, 0, 1, 0, 1, 1},
    {0.5f, -0.5f, -0.5f, 0, -1, 0, 0, 1},  {0.5f, -0.5f, 0.5f, 0, -1, 0, 0, 0},   {-0.5f, -0.5f, 0.5f, 0, -1, 0, 1, 0},
    {-0.5f, -0.5f, -0.5f, 0, -1, 0, 1, 1}, {-0.5f, -0.5f, 0.5f, 0, 0, 1, 1, 1},   {0.5f, -0.5f, 0.5f, 0, 0, 1, 0, 1},
    {0.5f, 0.5f, 0.5f, 0, 0, 1, 0, 0},     {-0.5f, 0.5f, 0.5f, 0, 0, 1, 1, 0},    {0.5f, -0.5f, -0.5f, 0, 0, -1, 1, 1},
    {-0.5f, -0.5f, -0.5f, 0, 0, -1, 0, 1}, {-0.5f, 0.5f, -0.5f, 0, 0, -1, 0, 0},  {0.5f, 0.5f, -0.5f, 0, 0, -1, 1, 0},
};
constexpr uint32_t k_cube_indices[] = {
    0,  1,  2,  0,  2,  3,  4,  5,  6,  4,  6,  7,  8,  9,  10, 8,  10, 11,
    12, 13, 14, 12, 14, 15, 16, 17, 18, 16, 18, 19, 20, 21, 22, 20, 22, 23,
};

constexpr PrimitiveVertex k_pyramid_verts[] = {
    {0.5f, -0.5f, 0.5f, 0, -1, 0, 0, 0},
    {-0.5f, -0.5f, 0.5f, 0, -1, 0, 1, 0},
    {-0.5f, -0.5f, -0.5f, 0, -1, 0, 1, 1},
    {0.5f, -0.5f, -0.5f, 0, -1, 0, 0, 1},
    {-0.5f, -0.5f, 0.5f, 0, 0.4472f, 0.8944f, 1, 1},
    {0.5f, -0.5f, 0.5f, 0, 0.4472f, 0.8944f, 0, 1},
    {0.0f, 0.5f, 0.0f, 0, 0.4472f, 0.8944f, 0.5f, 0},
    {0.5f, -0.5f, 0.5f, 0.8944f, 0.4472f, 0, 1, 1},
    {0.5f, -0.5f, -0.5f, 0.8944f, 0.4472f, 0, 0, 1},
    {0.0f, 0.5f, 0.0f, 0.8944f, 0.4472f, 0, 0.5f, 0},
    {0.5f, -0.5f, -0.5f, 0, 0.4472f, -0.8944f, 1, 1},
    {-0.5f, -0.5f, -0.5f, 0, 0.4472f, -0.8944f, 0, 1},
    {0.0f, 0.5f, 0.0f, 0, 0.4472f, -0.8944f, 0.5f, 0},
    {-0.5f, -0.5f, -0.5f, -0.8944f, 0.4472f, 0, 1, 1},
    {-0.5f, -0.5f, 0.5f, -0.8944f, 0.4472f, 0, 0, 1},
    {0.0f, 0.5f, 0.0f, -0.8944f, 0.4472f, 0, 0.5f, 0},
};
constexpr uint32_t k_pyramid_indices[] = {
    0, 1, 2, 0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15,
};

// Front-facing vertices of the flat shapes; u runs towards -X so it reads correctly from +Z.
constexpr PrimitiveVertex k_tri_verts[] = {
    {0.000f, 0.500f, 0.f, 0, 0, 1, 0.5f, 0.0f},
    {-0.433f, -0.250f, 0.f, 0, 0, 1, 1.0f, 1.0f},
    {0.433f, -0.250f, 0.f, 0, 0, 1, 0.0f, 1.0f},
};
constexpr uint32_t        k_tri_indices[] = {0, 1, 2};
constexpr PrimitiveVertex k_quad_verts[]  = {
    {-0.5f, -0.5f, 0.f, 0, 0, 1, 1, 1},
    {0.5f, -0.5f, 0.f, 0, 0, 1, 0, 1},
    {0.5f, 0.5f, 0.f, 0, 0, 1, 0, 0},
    {-0.5f, 0.5f, 0.f, 0, 0, 1, 1, 0},
};
constexpr uint32_t k_quad_indices[] = {0, 1, 2, 0, 2, 3};

void build_circle(Vector<PrimitiveVertex>& verts, Vector<uint32_t>& indices, int segs = 32)
{
    verts.push_back({0, 0, 0, 0, 0, 1, 0.5f, 0.5f});
    for (int i = 0; i < segs; ++i)
    {
        const float a  = static_cast<float>(i) * 2.0f * static_cast<float>(Math::pi) / static_cast<float>(segs);
        const float cx = Math::cos(a) * 0.5f;
        const float cy = Math::sin(a) * 0.5f;
        verts.push_back({cx, cy, 0, 0, 0, 1, 0.5f - cx, 0.5f - cy});
    }
    for (int i = 0; i < segs; ++i)
    {
        indices.push_back(0);
        indices.push_back(static_cast<uint32_t>(1 + i));
        indices.push_back(static_cast<uint32_t>(1 + (i + 1) % segs));
    }
}

void build_sphere(Vector<PrimitiveVertex>& verts, Vector<uint32_t>& indices, int rings = 16, int segs = 32)
{
    verts.reserve(static_cast<size_t>((rings + 1) * (segs + 1)));
    indices.reserve(static_cast<size_t>(rings * segs * 6));

    const float k_pi = static_cast<float>(Math::pi);
    for (int r = 0; r <= rings; ++r)
    {
        const float phi = k_pi * static_cast<float>(r) / static_cast<float>(rings);
        const float sp  = Math::sin(phi);
        const float cp  = Math::cos(phi);
        for (int s = 0; s <= segs; ++s)
        {
            const float theta = 2.0f * k_pi * static_cast<float>(s) / static_cast<float>(segs);
            const float nx    = sp * Math::cos(theta);
            const float ny    = cp;
            const float nz    = sp * Math::sin(theta);
            verts.push_back({0.5f * nx, 0.5f * ny, 0.5f * nz, nx, ny, nz,
                             static_cast<float>(s) / static_cast<float>(segs),
                             static_cast<float>(r) / static_cast<float>(rings)});
        }
    }
    for (int r = 0; r < rings; ++r)
    {
        for (int s = 0; s < segs; ++s)
        {
            const uint32_t i0 = static_cast<uint32_t>(r * (segs + 1) + s);
            const uint32_t i1 = i0 + 1;
            const uint32_t i2 = i0 + static_cast<uint32_t>(segs + 1);
            const uint32_t i3 = i2 + 1;
            indices.push_back(i0);
            indices.push_back(i1);
            indices.push_back(i2);
            indices.push_back(i1);
            indices.push_back(i3);
            indices.push_back(i2);
        }
    }
}

// Scene materials cull back faces, so flat shapes need a second side with its own u.
void add_back_side(PrimitiveGeometry& geometry)
{
    const uint32_t front_vertices = static_cast<uint32_t>(geometry.vertices.size());
    const size_t   front_indices  = geometry.indices.size();
    for (uint32_t i = 0; i < front_vertices; ++i)
    {
        PrimitiveVertex back = geometry.vertices[i];
        back.nz              = -back.nz;
        back.u               = 1.0f - back.u;
        geometry.vertices.push_back(back);
    }
    for (size_t i = 0; i < front_indices; i += 3)
    {
        geometry.indices.push_back(front_vertices + geometry.indices[i]);
        geometry.indices.push_back(front_vertices + geometry.indices[i + 2]);
        geometry.indices.push_back(front_vertices + geometry.indices[i + 1]);
    }
}

template <size_t V, size_t I>
PrimitiveGeometry from_tables(const PrimitiveVertex (&vertices)[V], const uint32_t (&indices)[I], float radius)
{
    return {{std::begin(vertices), std::end(vertices)}, {std::begin(indices), std::end(indices)}, radius};
}

} // namespace

PrimitiveGeometry make_sphere(int rings, int segments)
{
    PrimitiveGeometry geometry;
    geometry.bounds_radius = 0.5f;
    build_sphere(geometry.vertices, geometry.indices, rings, segments);
    return geometry;
}

PrimitiveGeometry make_primitive(PrimitiveShape shape)
{
    PrimitiveGeometry geometry;
    switch (shape)
    {
        case PrimitiveShape::Triangle:
            geometry = from_tables(k_tri_verts, k_tri_indices, 0.5f);
            add_back_side(geometry);
            break;
        case PrimitiveShape::Plane:
            geometry = from_tables(k_quad_verts, k_quad_indices, 0.7071068f);
            add_back_side(geometry);
            break;
        case PrimitiveShape::Cube:
            geometry = from_tables(k_cube_verts, k_cube_indices, 0.8660254f);
            break;
        case PrimitiveShape::Circle:
            geometry.bounds_radius = 0.5f;
            build_circle(geometry.vertices, geometry.indices);
            add_back_side(geometry);
            break;
        case PrimitiveShape::Sphere:
            geometry.bounds_radius = 0.5f;
            build_sphere(geometry.vertices, geometry.indices);
            break;
        case PrimitiveShape::Pyramid:
            geometry = from_tables(k_pyramid_verts, k_pyramid_indices, 0.8660254f);
            break;
    }
    generate_tangents(geometry.vertices, geometry.indices);
    return geometry;
}

} // namespace Ignis
