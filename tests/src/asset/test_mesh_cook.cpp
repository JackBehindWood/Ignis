#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Asset/AssetMesh.h"

using namespace Ignis;

namespace
{

SharedPtr<AssetMesh> cook_obj(const Path& dir, const String& obj)
{
    const Path source = dir / "mesh.obj";
    BinaryWriter(source).write_bytes(obj.data(), obj.size());

    AssetManagerConfig config;
    config.compiled_root       = dir / "compiled";
    config.enable_file_watcher = false;

    AssetManager& assets = AssetManager::get();
    assets.shutdown();
    assets.init(config);
    const AssetID        id   = assets.import(source, AssetType::Mesh, true);
    SharedPtr<AssetMesh> mesh = assets.load_sync<AssetMesh>(id);
    assets.shutdown();
    return mesh;
}

Array<float, 8> corner(const AssetMesh& mesh, size_t index)
{
    Array<float, 8> out{};
    std::memcpy(out.data(), mesh.get_vertices().data() + mesh.get_indices()[index] * mesh.get_vertex_stride(),
                sizeof(out));
    return out;
}

} // namespace

TEST_SUITE("MeshCook")
{
    TEST_CASE("a_mesh_with_more_than_65535_positions_keeps_every_corner")
    {
        IgnisTests::init_log();
        constexpr int k_side = 257;

        Stringstream obj;
        for (int y = 0; y < k_side; ++y)
        {
            for (int x = 0; x < k_side; ++x)
            {
                obj << "v " << x << ' ' << y << " 0\nvt " << x << ' ' << y << "\nvn 0 0 1\n";
            }
        }
        for (int y = 0; y + 1 < k_side; ++y)
        {
            for (int x = 0; x + 1 < k_side; ++x)
            {
                const int a = y * k_side + x + 1;
                obj << 'f';
                for (const int i : {a, a + 1, a + k_side + 1})
                {
                    obj << ' ' << i << '/' << i << '/' << i;
                }
                obj << '\n';
            }
        }

        const SharedPtr<AssetMesh> mesh = cook_obj(IgnisTests::make_temp_dir("mesh_cook_large"), obj.str());
        REQUIRE(mesh);

        // Only the first position of the last row belongs to no triangle.
        CHECK(mesh->get_vertices().size() / mesh->get_vertex_stride() == k_side * k_side - 1);

        size_t index = 0;
        size_t wrong = 0;
        for (int y = 0; y + 1 < k_side; ++y)
        {
            for (int x = 0; x + 1 < k_side; ++x)
            {
                const Pair<int, int> expected[3] = {{x, y}, {x + 1, y + 1}, {x + 1, y}};
                for (const auto& [ex, ey] : expected)
                {
                    const Array<float, 8> v = corner(*mesh, index++);
                    wrong += v[0] != -float(ex) || v[1] != float(ey) || v[6] != float(ex) || v[7] != 1.0f - float(ey);
                }
            }
        }
        CHECK(wrong == 0);
    }

    TEST_CASE("missing_and_relative_face_indices_resolve")
    {
        IgnisTests::init_log();
        const String obj = "v 1 0 0\nv 2 0 0\nv 3 0 0\nvt 0.5 0.5\nvn 0 0 1\nf -3 -2 -1\n";

        const SharedPtr<AssetMesh> mesh = cook_obj(IgnisTests::make_temp_dir("mesh_cook_relative"), obj);
        REQUIRE(mesh);
        REQUIRE(mesh->get_indices().size() == 3);
        const float expected_x[3] = {-1.0f, -3.0f, -2.0f};
        for (size_t i = 0; i < 3; ++i)
        {
            const Array<float, 8> v = corner(*mesh, i);
            CHECK(v[0] == expected_x[i]);
            CHECK(v[5] == 0.0f); // no normal named
            CHECK(v[6] == 0.0f); // no uv named
        }
    }

    TEST_CASE("texture_coordinates_are_flipped_to_a_top_left_origin")
    {
        IgnisTests::init_log();
        const String obj = "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0.25 0.25\nvn 0 0 1\nf 1/1/1 2/1/1 3/1/1\n";

        const SharedPtr<AssetMesh> mesh = cook_obj(IgnisTests::make_temp_dir("mesh_cook_uv"), obj);
        REQUIRE(mesh);
        CHECK(corner(*mesh, 0)[6] == 0.25f);
        CHECK(corner(*mesh, 0)[7] == 0.75f);
    }

    TEST_CASE("faces_without_normals_get_area_weighted_smooth_ones")
    {
        IgnisTests::init_log();
        // Two faces share the edge 1-2: one in XY, and one in XZ with three times the area.
        const String obj = "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 0 0 3\nf 1 2 3\nf 1 4 2\n";

        const SharedPtr<AssetMesh> mesh = cook_obj(IgnisTests::make_temp_dir("mesh_cook_normals"), obj);
        REQUIRE(mesh);
        REQUIRE(mesh->get_indices().size() == 6);

        const Array<float, 8> shared = corner(*mesh, 0);
        CHECK(shared[3] == doctest::Approx(0.0f));
        CHECK(shared[4] == doctest::Approx(3.0f / std::sqrt(10.0f)));
        CHECK(shared[5] == doctest::Approx(1.0f / std::sqrt(10.0f)));
        CHECK(corner(*mesh, 1)[5] == doctest::Approx(1.0f)); // only in the XY face
    }

    TEST_CASE("right_handed_sources_are_mirrored_in_x_and_keep_their_front")
    {
        IgnisTests::init_log();
        // A quad at x = 1..3 facing +Z, with u to the right and v up, as a right-handed tool exports it.
        const String obj = "v 1 0 0\nv 3 0 0\nv 3 1 0\nv 1 1 0\nvt 0 0\nvt 1 0\nvt 1 1\nvt 0 1\n"
                           "vn 0.6 0 0.8\nf 1/1/1 2/2/1 3/3/1 4/4/1\n";

        const SharedPtr<AssetMesh> mesh = cook_obj(IgnisTests::make_temp_dir("mesh_cook_handed"), obj);
        REQUIRE(mesh);
        REQUIRE(mesh->get_indices().size() == 6);

        CHECK(mesh->get_bounds_min().x == -3.0f);
        CHECK(mesh->get_bounds_max().x == -1.0f);
        CHECK(mesh->get_bounds_center().x == doctest::Approx(-2.0f));

        for (size_t t = 0; t < 2; ++t)
        {
            const Array<float, 8> a = corner(*mesh, t * 3);
            const Array<float, 8> b = corner(*mesh, t * 3 + 1);
            const Array<float, 8> c = corner(*mesh, t * 3 + 2);
            CHECK(a[3] == doctest::Approx(-0.6f));

            const Math::Vec3f e1{b[0] - a[0], b[1] - a[1], b[2] - a[2]};
            const Math::Vec3f e2{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
            // Front faces: the winding agrees with the outward +Z.
            CHECK(e1.cross(e2).z > 0.0f);

            const float       du1 = b[6] - a[6], dv1 = b[7] - a[7], du2 = c[6] - a[6], dv2 = c[7] - a[7];
            const float       det  = du1 * dv2 - du2 * dv1;
            const Math::Vec3f dpdu = (e1 * dv2 - e2 * dv1) * (1.0f / det);
            const Math::Vec3f dpdv = (e2 * du1 - e1 * du2) * (1.0f / det);
            // Seen from the front, the texture is not mirrored.
            CHECK(dpdu.cross(dpdv).z > 0.0f);
        }
    }

    TEST_CASE("triangles_are_grouped_into_one_submesh_per_material")
    {
        IgnisTests::init_log();
        const String obj = "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 5 0 0\nv 6 0 0\nv 5 1 0\n"
                           "usemtl red\nf 1 2 3\nusemtl blue\nf 4 5 6\nusemtl red\nf 1 3 2\n";

        const SharedPtr<AssetMesh> mesh = cook_obj(IgnisTests::make_temp_dir("mesh_cook_submesh"), obj);
        REQUIRE(mesh);
        const Vector<MeshSubmesh>& parts = mesh->get_submeshes();
        REQUIRE(parts.size() == 2);
        CHECK(parts[0].name == "red");
        CHECK(parts[0].first_index == 0);
        CHECK(parts[0].index_count == 6);
        CHECK(parts[1].name == "blue");
        CHECK(parts[1].first_index == 6);
        CHECK(parts[1].index_count == 3);
        CHECK(parts[1].bounds_center.x == doctest::Approx(-5.5f));
        CHECK(parts[1].bounds_radius == doctest::Approx(Math::sqrt(0.5f)));
        for (size_t i = 6; i < 9; ++i)
        {
            CHECK(corner(*mesh, i)[0] <= -5.0f);
        }
    }
}
