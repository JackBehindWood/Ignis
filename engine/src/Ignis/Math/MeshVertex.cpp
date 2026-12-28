#include "igpch.h"
#include "MeshVertex.h"

#include "Ignis/Math/Vec3.h"

namespace Ignis
{

void generate_tangents(Vector<MeshVertex>& vertices, Vector<uint32_t>& indices)
{
    const auto position = [&](uint32_t i) { return Math::Vec3f{vertices[i].px, vertices[i].py, vertices[i].pz}; };
    const auto normal   = [&](uint32_t i) { return Math::Vec3f{vertices[i].nx, vertices[i].ny, vertices[i].nz}; };

    constexpr uint32_t  k_none = UINT32_MAX;
    Vector<float>       side(vertices.size(), 0.0f);
    Vector<uint32_t>    twin(vertices.size(), k_none);
    Vector<Math::Vec3f> sums(vertices.size(), Math::Vec3f::zero());

    for (size_t t = 0; t + 2 < indices.size(); t += 3)
    {
        const uint32_t    corner[3] = {indices[t], indices[t + 1], indices[t + 2]};
        const MeshVertex& a         = vertices[corner[0]];
        const float       du1       = vertices[corner[1]].u - a.u;
        const float       dv1       = vertices[corner[1]].v - a.v;
        const float       du2       = vertices[corner[2]].u - a.u;
        const float       dv2       = vertices[corner[2]].v - a.v;
        const float       det       = du1 * dv2 - du2 * dv1;
        const Math::Vec3f e1        = position(corner[1]) - position(corner[0]);
        const Math::Vec3f e2        = position(corner[2]) - position(corner[0]);
        if (Math::abs(det) < 1e-12f)
        {
            continue;
        }
        const Math::Vec3f along_u = (e1 * dv2 - e2 * dv1) * (1.0f / det);
        const Math::Vec3f along_v = (e2 * du1 - e1 * du2) * (1.0f / det);
        if (along_u.length() <= 0.0f)
        {
            continue;
        }

        for (int k = 0; k < 3; ++k)
        {
            uint32_t          i  = corner[k];
            const Math::Vec3f to = (position(corner[(k + 1) % 3]) - position(i)).normalized();
            const Math::Vec3f of = (position(corner[(k + 2) % 3]) - position(i)).normalized();
            // Weighted by the corner's angle, so how a face is triangulated does not tilt the result.
            const float angle = std::acos(Math::clamp(to.dot(of), -1.0f, 1.0f));
            // Normal maps are green up and v runs down.
            const float w = normal(i).cross(along_u).dot(along_v) < 0.0f ? 1.0f : -1.0f;

            if (side[i] != 0.0f && side[i] != w)
            {
                if (twin[i] == k_none)
                {
                    twin[i] = static_cast<uint32_t>(vertices.size());
                    vertices.push_back(MeshVertex(vertices[i]));
                    side.push_back(w);
                    sums.push_back(Math::Vec3f::zero());
                    twin.push_back(k_none);
                }
                i              = twin[i];
                indices[t + k] = i;
            }
            side[i] = w;
            sums[i] = sums[i] + along_u.normalized() * angle;
        }
    }

    for (uint32_t i = 0; i < vertices.size(); ++i)
    {
        const Math::Vec3f n       = normal(i);
        const Math::Vec3f tangent = sums[i] - n * n.dot(sums[i]);
        const float       length  = tangent.length();
        const bool        usable  = length > 1e-6f;
        vertices[i].tx            = usable ? tangent.x / length : 0.0f;
        vertices[i].ty            = usable ? tangent.y / length : 0.0f;
        vertices[i].tz            = usable ? tangent.z / length : 0.0f;
        vertices[i].tw            = usable ? side[i] : 0.0f;
    }
}

MeshGeometry make_geometry(const MeshVertex* vertices, uint32_t vertex_count, const uint32_t* indices,
                           uint32_t index_count)
{
    MeshGeometry geometry{vertices, indices, index_count, {}, {}};
    for (uint32_t i = 0; i < vertex_count; ++i)
    {
        const Math::Vec3f p{vertices[i].px, vertices[i].py, vertices[i].pz};
        if (i == 0)
        {
            geometry.min = geometry.max = p;
        }
        geometry.min = {Math::min(geometry.min.x, p.x), Math::min(geometry.min.y, p.y), Math::min(geometry.min.z, p.z)};
        geometry.max = {Math::max(geometry.max.x, p.x), Math::max(geometry.max.y, p.y), Math::max(geometry.max.z, p.z)};
    }
    return geometry;
}

} // namespace Ignis
