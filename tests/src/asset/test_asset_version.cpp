#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Asset/AssetManager.h"
#include "Ignis/Asset/AssetTexture2D.h"

using namespace Ignis;

namespace
{

constexpr size_t k_version_offset = 4; // after the four magic bytes

uint8_t version_of(const Path& binary)
{
    BinaryReader r(binary);
    uint8_t      header[k_version_offset + 1] = {};
    r.read_bytes(header, sizeof(header));
    return header[k_version_offset];
}

bool load_once(const Path& source, const Path& compiled_root, Path& out_compiled)
{
    AssetManagerConfig config;
    config.compiled_root       = compiled_root;
    config.enable_file_watcher = false;

    AssetManager& assets = AssetManager::get();
    assets.shutdown();
    assets.init(config);
    const AssetID id = assets.import(source, AssetType::Texture2D, true);
    const bool    ok = assets.load_sync<AssetTexture2D>(id) != nullptr && assets.get_state(id) == AssetState::Ready;
    out_compiled     = assets.registry().get(id)->compiled_path;
    assets.shutdown();
    return ok;
}

} // namespace

TEST_SUITE("AssetVersion")
{
    TEST_CASE("a_binary_from_another_format_version_is_recooked")
    {
        IgnisTests::init_log();
        const Path dir    = IgnisTests::make_temp_dir("asset_version");
        const Path source = dir / "texel.tga";
        // 1x1 uncompressed 32-bit TGA.
        const uint8_t tga[] = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 32, 8, 10, 20, 30, 255};
        BinaryWriter(source).write_bytes(tga, sizeof(tga));

        Path compiled;
        REQUIRE(load_once(source, dir / "compiled", compiled));
        const uint8_t current = version_of(compiled);

        {
            std::fstream file(compiled, std::ios::in | std::ios::out | std::ios::binary);
            file.seekp(k_version_offset);
            file.put(static_cast<char>(current - 1));
        }
        REQUIRE(version_of(compiled) == current - 1);

        REQUIRE(load_once(source, dir / "compiled", compiled));
        CHECK(version_of(compiled) == current);
    }
}
