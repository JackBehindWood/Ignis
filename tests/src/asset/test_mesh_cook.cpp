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
    std::memcpy(out.data(), mesh.get_vertices().data() + mesh.get_indices()[index] * sizeof(out), sizeof(out));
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
        CHECK(mesh->get_vertices().size() / 32 == k_side * k_side - 1);

        size_t index = 0;
        size_t wrong = 0;
        for (int y = 0; y + 1 < k_side; ++y)
        {
            for (int x = 0; x + 1 < k_side; ++x)
            {
                const Pair<int, int> expected[3] = {{x, y}, {x + 1, y}, {x + 1, y + 1}};
                for (const auto& [ex, ey] : expected)
                {
                    const Array<float, 8> v = corner(*mesh, index++);
                    wrong += v[0] != float(ex) || v[1] != float(ey) || v[6] != float(ex) || v[7] != 1.0f - float(ey);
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
        for (size_t i = 0; i < 3; ++i)
        {
            const Array<float, 8> v = corner(*mesh, i);
            CHECK(v[0] == float(i + 1));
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
        CHECK(corner(*mesh, 2)[5] == doctest::Approx(1.0f)); // only in the XY face
    }
}
