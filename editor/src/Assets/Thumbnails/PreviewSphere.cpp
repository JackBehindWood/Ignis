#include <Ignis.h>
#include "Assets/Thumbnails/PreviewSphere.h"

#include <Ignis/Math/MeshVertex.h>

namespace Ignis
{

SharedPtr<RenderMesh> make_preview_sphere()
{
    constexpr uint32_t k_lat = 12;
    constexpr uint32_t k_lon = 24;

    Vector<MeshVertex> verts;
    Vector<uint32_t>   indices;
    verts.reserve((k_lat + 1) * (k_lon + 1));
    indices.reserve(k_lat * k_lon * 6);

    for (uint32_t i = 0; i <= k_lat; ++i)
    {
        const float phi = static_cast<float>(i) / k_lat * Math::pi;
        const float sp  = Math::sin(phi);
        const float cp  = Math::cos(phi);
        for (uint32_t j = 0; j <= k_lon; ++j)
        {
            const float theta = static_cast<float>(j) / k_lon * Math::tau;
            const float st    = Math::sin(theta);
            const float ct    = Math::cos(theta);
            MeshVertex  v{};
            v.px = sp * ct;
            v.py = cp;
            v.pz = sp * st;
            v.nx = v.px;
            v.ny = v.py;
            v.nz = v.pz;
            v.u  = static_cast<float>(j) / k_lon;
            v.v  = static_cast<float>(i) / k_lat;
            verts.push_back(v);
        }
    }

    for (uint32_t i = 0; i < k_lat; ++i)
    {
        for (uint32_t j = 0; j < k_lon; ++j)
        {
            const uint32_t a = i * (k_lon + 1) + j;
            const uint32_t b = a + 1;
            const uint32_t c = a + (k_lon + 1);
            const uint32_t d = c + 1;
            indices.push_back(a);
            indices.push_back(b);
            indices.push_back(c);
            indices.push_back(b);
            indices.push_back(d);
            indices.push_back(c);
        }
    }

    generate_tangents(verts, indices);
    return RenderMesh::create(verts.data(), static_cast<uint32_t>(verts.size() * sizeof(MeshVertex)), indices.data(),
                              static_cast<uint32_t>(indices.size()), GRIIndexFormat::Uint32, {0, 0, 0}, 1.0f);
}

} // namespace Ignis
