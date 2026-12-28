#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Asset/AssetMesh.h"
#include "Ignis/Asset/Handlers/MeshHandler.h"
#include "Ignis/Rendering/Resources/PrimitiveMeshes.h"

using namespace Ignis;

namespace
{

// Triangles that face away from their normals, or that show their texture mirrored.
Pair<int, int> count_wrong(const PrimitiveVertex* vertices, const Vector<uint32_t>& indices)
{
    Pair<int, int> wrong{0, 0};
    for (size_t i = 0; i < indices.size(); i += 3)
    {
        const PrimitiveVertex& a = vertices[indices[i]];
        const PrimitiveVertex& b = vertices[indices[i + 1]];
        const PrimitiveVertex& c = vertices[indices[i + 2]];
        const Math::Vec3f      e1{b.px - a.px, b.py - a.py, b.pz - a.pz};
        const Math::Vec3f      e2{c.px - a.px, c.py - a.py, c.pz - a.pz};
        const Math::Vec3f      face = e1.cross(e2);
        if (face.length() < 1e-6f)
        {
            continue; // the sphere's poles
        }
        const Math::Vec3f normal{a.nx + b.nx + c.nx, a.ny + b.ny + c.ny, a.nz + b.nz + c.nz};
        wrong.first += face.dot(normal) <= 0.0f;

        const float       du1 = b.u - a.u, dv1 = b.v - a.v, du2 = c.u - a.u, dv2 = c.v - a.v;
        const float       det  = du1 * dv2 - du2 * dv1;
        const Math::Vec3f dpdu = (e1 * dv2 - e2 * dv1) * (1.0f / det);
        const Math::Vec3f dpdv = (e2 * du1 - e1 * du2) * (1.0f / det);
        wrong.second += dpdu.cross(dpdv).dot(normal) <= 0.0f;
    }
    return wrong;
}

} // namespace

TEST_SUITE("Primitives")
{
    TEST_CASE("every_shape_faces_outwards_with_unmirrored_texture_coordinates")
    {
        for (int shape = 0; shape < 6; ++shape)
        {
            CAPTURE(shape);
            const PrimitiveGeometry geometry = make_primitive(static_cast<PrimitiveShape>(shape));
            REQUIRE_FALSE(geometry.indices.empty());
            const auto [winding, mirrored] = count_wrong(geometry.vertices.data(), geometry.indices);
            CHECK(winding == 0);
            CHECK(mirrored == 0);
        }
    }

    TEST_CASE("the_fallback_cube_has_unmirrored_texture_coordinates")
    {
        IgnisTests::init_log();
        const SharedPtr<Asset> asset = MeshHandler().create_default_fallback();
        const auto*            mesh  = static_cast<const AssetMesh*>(asset.get());
        const auto [winding, mirrored] =
            count_wrong(reinterpret_cast<const PrimitiveVertex*>(mesh->get_vertices().data()), mesh->get_indices());
        CHECK(winding == 0);
        CHECK(mirrored == 0);
    }
}
