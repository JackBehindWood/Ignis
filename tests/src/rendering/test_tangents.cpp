#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Asset/AssetTexture2D.h"

using namespace Ignis;
using namespace IgnisTests;

namespace
{

// A unit quad facing -Z; u runs towards +X when mirrored is false, v always runs down.
MeshVertex quad_vertex(float x, float y, bool mirrored)
{
    const float u = mirrored ? -x : x;
    return {x, y, 0.0f, 0.0f, 0.0f, -1.0f, u, -y};
}

} // namespace

TEST_SUITE("Tangents")
{
    TEST_CASE("tangents_follow_u_and_the_bitangent_points_up_the_texture")
    {
        for (const bool mirrored : {false, true})
        {
            Vector<MeshVertex> vertices = {quad_vertex(0, 0, mirrored), quad_vertex(0, 1, mirrored),
                                           quad_vertex(1, 0, mirrored)};
            Vector<uint32_t>   indices  = {0, 1, 2};
            generate_tangents(vertices, indices);

            const MeshVertex& v = vertices[0];
            CHECK(v.tx == doctest::Approx(mirrored ? -1.0f : 1.0f));
            const Math::Vec3f bitangent = Math::Vec3f{v.nx, v.ny, v.nz}.cross({v.tx, v.ty, v.tz}) * v.tw;
            CHECK(bitangent.y == doctest::Approx(1.0f));
        }
    }

    TEST_CASE("a_vertex_shared_by_mirrored_uvs_is_split")
    {
        // Two triangles meeting on x = 0, the left one with u mirrored.
        Vector<MeshVertex> vertices = {quad_vertex(0, 0, false), quad_vertex(0, 1, false), quad_vertex(1, 0, false),
                                       quad_vertex(-1, 0, true)};
        Vector<uint32_t>   indices  = {0, 1, 2, 0, 3, 1};
        generate_tangents(vertices, indices);

        CHECK(vertices.size() == 6);
        CHECK(vertices[indices[0]].tx == doctest::Approx(1.0f));
        CHECK(vertices[indices[3]].tx == doctest::Approx(-1.0f));
        CHECK(vertices[indices[0]].tw == -vertices[indices[3]].tw);
    }

    TEST_CASE("a_tilted_normal_map_is_lit_from_the_side_it_tilts_to")
    {
        init_renderer();
        const Path dir = make_temp_dir("tangent_maps");
        // 1x1 TGA normals tilted towards +u and towards up, stored BGRA.
        const auto write = [&](const char* name, uint8_t red, uint8_t green)
        {
            const uint8_t tga[] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 32, 8, 218, green, red, 255};
            BinaryWriter(dir / name).write_bytes(tga, sizeof(tga));
        };
        write("right.tga", 218, 128);
        write("up.tga", 128, 218);

        AssetManagerConfig config;
        config.compiled_root       = dir / "compiled";
        config.enable_file_watcher = false;
        AssetManager& assets       = AssetManager::get();
        assets.shutdown();
        assets.init(config);

        const auto brightness = [&](const char* map, Math::Vec3f light, float scale_x)
        {
            const AssetID id = assets.import(dir / map, AssetType::Texture2D, true);
            REQUIRE(assets.load_sync<AssetTexture2D>(id));
            Scene  scene;
            Entity wall = add_shape(scene, PrimitiveShape::Plane, {}, {6.0f * scale_x, 6.0f, 1.0f});
            wall.get_component<MaterialComponent>().normal_tex       = id;
            wall.get_component<MaterialComponent>().roughness_factor = 1.0f;
            Entity lamp                                              = scene.create_entity("sun");
            auto&  sun                                               = lamp.add_component<DirectionalLightComponent>();
            IgnisTests::aim(lamp, light);
            sun.cast_shadows = false;
            return render(scene, look_from({0.0f, 0.0f, -5.0f})).at(0.0f, 0.0f).x;
        };

        // The plane's front faces +Z; seen from -Z its back is shown, whose u runs towards +X on screen.
        const Math::Vec3f from_right{-0.8f, 0.0f, 0.6f};
        const Math::Vec3f from_left{0.8f, 0.0f, 0.6f};
        const Math::Vec3f from_above{0.0f, -0.8f, 0.6f};
        const Math::Vec3f from_below{0.0f, 0.8f, 0.6f};
        CHECK(brightness("up.tga", from_above, 1.0f) > brightness("up.tga", from_below, 1.0f) + 30.0f);
        CHECK(brightness("right.tga", from_right, 1.0f) > brightness("right.tga", from_left, 1.0f) + 30.0f);
        // Mirroring the instance mirrors the tilt with it.
        CHECK(brightness("right.tga", from_left, -1.0f) > brightness("right.tga", from_right, -1.0f) + 30.0f);
        assets.shutdown();
    }
}
