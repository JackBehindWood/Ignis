#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/scene.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Asset/AssetMesh.h"
#include "Ignis/Asset/AssetTexture2D.h"
#include "Ignis/Rendering/Materials/Material.h"
#include "Ignis/Scene/MaterialResolver.h"
#include "Core/ConsoleSink.h"

using namespace Ignis;
using namespace IgnisTests;

namespace
{

constexpr uint64_t k_two_quads = 0x7E57'1000u;

// Two planes side by side, one submesh each.
Entity add_two_quads(Scene& scene)
{
    init_renderer();
    if (!Renderer::get_resource_cache().find_mesh(k_two_quads))
    {
        const PrimitiveGeometry plane = make_primitive(PrimitiveShape::Plane);
        Vector<PrimitiveVertex> vertices;
        Vector<uint32_t>        indices;
        Vector<MeshSubmesh>     parts;
        for (const float x : {-1.0f, 1.0f})
        {
            const uint32_t base  = static_cast<uint32_t>(vertices.size());
            const uint32_t first = static_cast<uint32_t>(indices.size());
            for (PrimitiveVertex v : plane.vertices)
            {
                v.px += x;
                vertices.push_back(v);
            }
            for (const uint32_t index : plane.indices)
            {
                indices.push_back(base + index);
            }
            parts.push_back(
                {"", first, static_cast<uint32_t>(plane.indices.size()), {x, 0.0f, 0.0f}, plane.bounds_radius});
        }
        Vector<uint8_t> bytes(vertices.size() * sizeof(PrimitiveVertex));
        std::memcpy(bytes.data(), vertices.data(), bytes.size());

        AssetMesh mesh(AssetID{k_two_quads}, bytes, indices, sizeof(PrimitiveVertex));
        mesh.set_bounds({}, 2.0f);
        mesh.set_submeshes(parts);
        register_scene_mesh(k_two_quads, mesh);
        StaticGeometryBatcher::get().flush_to_gpu();
    }

    Entity entity = scene.create_entity("quads");
    entity.add_component<TransformComponent>();
    entity.add_component<MeshRendererComponent>().mesh_id = AssetID{k_two_quads};
    entity.add_component<MaterialComponent>();
    return entity;
}

} // namespace

TEST_SUITE("Submeshes")
{
    TEST_CASE("every_submesh_of_every_entity_is_drawn")
    {
        Scene        scene;
        const Entity first                                    = add_two_quads(scene);
        Entity       second                                   = add_two_quads(scene);
        second.get_component<TransformComponent>().position.y = 1.5f;
        Entity sun                                            = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, {0.0f, 0.0f, 1.0f});

        SceneExtractor extractor;
        extractor.prepare(scene);
        const CameraData camera = look_from({0.0f, 0.0f, -8.0f});
        CHECK(extractor.extract(scene, camera).caster_proxies.size() == 4);

        const Image image = render(scene, camera);
        const float empty = image.at(0.9f, 0.9f).x;
        CHECK(image.at(-0.3f, 0.0f).x > empty + 20.0f);
        CHECK(image.at(0.3f, 0.0f).x > empty + 20.0f);
    }

    TEST_CASE("a_listed_material_covers_its_slot_only")
    {
        Scene          scene;
        Entity         entity = add_two_quads(scene);
        SceneExtractor extractor;
        extractor.prepare(scene);

        constexpr uint64_t   k_listed = 0x7E57'2000u;
        RenderResourceCache& cache    = Renderer::get_resource_cache();
        cache.register_material(k_listed, cache.find_material(k_fallback_material_key));
        entity.get_component<MeshRendererComponent>().materials = {AssetID{0}, AssetID{k_listed}};

        const RenderScene& drawn = extractor.extract(scene, look_from({0.0f, 0.0f, -8.0f}));
        REQUIRE(drawn.caster_proxies.size() == 2);
        for (const DrawProxy& proxy : drawn.caster_proxies)
        {
            const bool second_quad = drawn.cull_proxies[proxy.entity_index].world_center.x > 0.0f;
            CHECK((proxy.mat_key == k_listed) == second_quad);
        }
    }
}

TEST_SUITE("PackedMaps")
{
    TEST_CASE("roughness_reads_green_and_metallic_reads_blue")
    {
        init_renderer();
        const Path dir = IgnisTests::make_temp_dir("packed_maps");
        // 1x1 uncompressed TGA, pixels stored BGRA.
        const uint8_t tga[] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 32, 8, 192, 64, 0, 255};
        BinaryWriter(dir / "mr.tga").write_bytes(tga, sizeof(tga));

        AssetManagerConfig config;
        config.compiled_root       = dir / "compiled";
        config.enable_file_watcher = false;
        AssetManager& assets       = AssetManager::get();
        assets.shutdown();
        assets.init(config);
        const AssetID id = assets.import(dir / "mr.tga", AssetType::Texture2D, true);
        REQUIRE(assets.load_sync<AssetTexture2D>(id));

        Scene  scene;
        Entity wall               = add_shape(scene, PrimitiveShape::Plane, {}, {6.0f, 6.0f, 1.0f});
        auto&  material           = wall.get_component<MaterialComponent>();
        material.roughness_tex    = id;
        material.metallic_tex     = id;
        material.roughness_factor = 1.0f;
        material.metallic_factor  = 1.0f;

        const CameraData camera = look_from({0.0f, 0.0f, -5.0f});
        CHECK(render(scene, camera, 64, 3).at(0.0f, 0.0f).x == doctest::Approx(64.0f).epsilon(0.03));
        CHECK(render(scene, camera, 64, 4).at(0.0f, 0.0f).x == doctest::Approx(192.0f).epsilon(0.03));
        assets.shutdown();
    }
}

TEST_SUITE("KnownLimits")
{
    TEST_CASE("a_mirrored_mesh_shows_its_front_faces")
    {
        const CameraData camera = look_from({1.0f, 1.0f, -4.0f});
        const auto       shot   = [&](float sign)
        {
            Scene scene;
            add_shape(scene, PrimitiveShape::Cube, {}, {sign, 1.0f, 1.0f});
            // Inside the cube: seen only if the faces towards the camera are culled.
            Entity core = add_shape(scene, PrimitiveShape::Sphere, {}, {0.6f, 0.6f, 0.6f});
            core.get_component<MaterialComponent>().albedo_colour = {1.0f, 0.0f, 0.0f, 1.0f};
            Entity sun                                            = scene.create_entity("sun");
            sun.add_component<DirectionalLightComponent>();
            IgnisTests::aim(sun, {-0.3f, -0.5f, 1.0f});
            return render(scene, camera);
        };
        const Image plain    = shot(1.0f);
        const Image mirrored = shot(-1.0f);
        CHECK(plain.at(0.0f, 0.0f).x > 20.0f);
        CHECK(mirrored.at(0.0f, 0.0f).y == doctest::Approx(plain.at(0.0f, 0.0f).y).epsilon(0.02));
    }

    TEST_CASE("a_mesh_renderer_without_a_mesh_loads_nothing")
    {
        init_renderer();
        IgnisTests::init_log();
        auto sink = std::make_shared<ConsoleSink>();
        Log::add_sink(sink);

        Scene scene;
        scene.create_entity("empty").add_component<MeshRendererComponent>();
        SceneExtractor extractor;
        extractor.prepare(scene);

        for (const LogEntry& entry : sink->snapshot())
        {
            CHECK(entry.message.find("invalid asset ID") == String::npos);
        }
    }

    TEST_CASE("a_distant_cutout_keeps_its_coverage")
    {
        init_renderer();
        const Path dir = IgnisTests::make_temp_dir("mip_coverage");
        // 64x64 TGA of one-texel columns, two in five opaque: averaged alpha is 0.4, under the 0.5 cutoff.
        Vector<uint8_t> tga = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 64, 0, 64, 0, 32, 8};
        for (int i = 0; i < 64 * 64; ++i)
        {
            const uint8_t alpha = (i % 64) % 5 < 2 ? 255 : 0;
            tga.insert(tga.end(), {255, 255, 255, alpha});
        }
        BinaryWriter(dir / "cutout.tga").write_bytes(tga.data(), tga.size());

        AssetManagerConfig config;
        config.compiled_root       = dir / "compiled";
        config.enable_file_watcher = false;
        AssetManager& assets       = AssetManager::get();
        assets.shutdown();
        assets.init(config);
        const AssetID id = assets.import(dir / "cutout.tga", AssetType::Texture2D, true);
        REQUIRE(assets.load_sync<AssetTexture2D>(id));

        Scene  scene;
        Entity wall           = add_shape(scene, PrimitiveShape::Plane);
        auto&  material       = wall.get_component<MaterialComponent>();
        material.albedo_tex   = id;
        material.alpha_cutoff = 0.5f;
        Entity sun            = scene.create_entity("sun");
        sun.add_component<DirectionalLightComponent>();
        IgnisTests::aim(sun, {0.0f, 0.0f, 1.0f});

        CHECK(render(scene, look_from({0.0f, 0.0f, -10.0f})).at(0.0f, 0.0f).x > 20.0f);
        assets.shutdown();
    }

    TEST_CASE("a_material_naming_a_missing_shader_draws_the_placeholder")
    {
        init_renderer();
        const Path   dir = IgnisTests::make_temp_dir("missing_shader");
        const String mat = "shader: nowhere.hlsl\n";
        BinaryWriter(dir / "broken.mat").write_bytes(mat.data(), mat.size());

        AssetManagerConfig config;
        config.compiled_root       = dir / "compiled";
        config.asset_root          = dir;
        config.enable_file_watcher = false;
        AssetManager& assets       = AssetManager::get();
        assets.shutdown();
        assets.init(config);
        const AssetID id = assets.import(dir / "broken.mat", AssetType::Material, true);
        REQUIRE(assets.load_sync<AssetMaterial>(id));

        const SharedPtr<Material> material = resolve_material(id);
        REQUIRE(material);
        CHECK(material->is_placeholder());
        assets.shutdown();
    }
}
