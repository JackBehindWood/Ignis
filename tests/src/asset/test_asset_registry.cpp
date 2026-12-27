#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Asset/AssetMesh.h"

using namespace Ignis;

namespace
{

constexpr const char* k_triangle = "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
constexpr const char* k_quad     = "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 1 1 0\nf 1 2 3\nf 2 4 3\n";

void write_text(const Path& path, const char* text)
{
    BinaryWriter(path).write_bytes(text, std::strlen(text));
}

void open_project(const Path& dir)
{
    AssetManagerConfig config;
    config.compiled_root       = dir / "cache";
    config.asset_root          = dir / "assets";
    config.registry_path       = dir / "AssetRegistry.yaml";
    config.enable_file_watcher = false;
    AssetManager::get().shutdown();
    AssetManager::get().init(config);
    AssetManager::get().load_registry();
}

size_t index_count(AssetID id)
{
    const auto mesh = AssetManager::get().load_sync<AssetMesh>(id);
    return mesh ? mesh->get_indices().size() : 0;
}

} // namespace

TEST_SUITE("AssetRegistry")
{
    TEST_CASE("pruning_keeps_registered_and_trashed_assets_until_reopened")
    {
        IgnisTests::init_log();
        const Path dir = IgnisTests::make_temp_dir("registry_prune");
        Filesystem::create_directories(dir / "assets");
        Filesystem::create_directories(dir / "cache");
        write_text(dir / "assets/m.obj", k_triangle);
        write_text(dir / "cache/orphan_0000000000000001.igasset", "x");
        AssetManager& assets = AssetManager::get();

        open_project(dir);
        const AssetID id       = assets.registry().find_by_source(dir / "assets/m.obj");
        const Path    compiled = assets.get_metadata(id).compiled_path;
        REQUIRE(index_count(id) == 3);

        // A delete moves the file to the trash, from where undo can bring it back.
        Filesystem::create_directories(dir / "trash");
        Filesystem::rename(dir / "assets/m.obj", dir / "trash/m.obj");
        assets.move_source(dir / "assets/m.obj", dir / "trash/m.obj");
        assets.prune_cache();
        CHECK_FALSE(Filesystem::exists(dir / "cache/orphan_0000000000000001.igasset"));
        CHECK(Filesystem::exists(compiled));

        open_project(dir);
        assets.prune_cache();
        CHECK_FALSE(Filesystem::exists(compiled));
        assets.shutdown();
    }

    TEST_CASE("ids_resolve_on_open_and_survive_moves")
    {
        IgnisTests::init_log();
        const Path dir = IgnisTests::make_temp_dir("registry");
        Filesystem::create_directories(dir / "assets/meshes");
        write_text(dir / "assets/meshes/m.obj", k_triangle);
        AssetManager& assets = AssetManager::get();

        open_project(dir);
        const AssetID id = assets.registry().find_by_source(dir / "assets/meshes/m.obj");
        REQUIRE(id);

        // Nothing has browsed to the file: the registry alone must resolve the id.
        open_project(dir);
        CHECK(index_count(id) == 3);

        Filesystem::rename(dir / "assets/meshes", dir / "assets/props");
        assets.move_source(dir / "assets/meshes", dir / "assets/props");
        open_project(dir);
        CHECK(assets.import(dir / "assets/props/m.obj", AssetType::Mesh, true) == id);
        CHECK(index_count(id) == 3);

        // A new file at the old path is a different asset.
        Filesystem::create_directories(dir / "assets/meshes");
        write_text(dir / "assets/meshes/m.obj", k_triangle);
        CHECK(assets.import(dir / "assets/meshes/m.obj", AssetType::Mesh, true) != id);

        assets.shutdown();
        CHECK(assets.registry().get_all().empty());
    }

    TEST_CASE("registering_an_id_clears_an_earlier_failed_load")
    {
        IgnisTests::init_log();
        const Path dir = IgnisTests::make_temp_dir("registry_failed");
        Filesystem::create_directories(dir / "assets");
        open_project(dir);
        AssetManager& assets = AssetManager::get();

        write_text(dir / "assets/m.obj", k_triangle);
        const AssetID id(std::hash<String>{}((dir / "assets/m.obj").string() + ":0"));
        CHECK(index_count(id) == 0);
        REQUIRE(assets.import(dir / "assets/m.obj", AssetType::Mesh, true) == id);
        CHECK(index_count(id) == 3);
        assets.shutdown();
    }

    TEST_CASE("a_reload_cooks_the_changed_source")
    {
        IgnisTests::init_log();
        const Path dir = IgnisTests::make_temp_dir("registry_reload");
        Filesystem::create_directories(dir / "assets");
        write_text(dir / "assets/m.obj", k_triangle);
        open_project(dir);
        AssetManager& assets = AssetManager::get();
        const AssetID id     = assets.import(dir / "assets/m.obj", AssetType::Mesh, true);
        REQUIRE(index_count(id) == 3);

        write_text(dir / "assets/m.obj", k_quad);
        assets.flag_for_reload(id);
        for (int i = 0; i < 100; ++i)
        {
            assets.update(100.0f);
        }
        CHECK(index_count(id) == 6);
        assets.shutdown();
    }
}
