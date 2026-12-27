#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

using namespace Ignis;

namespace
{

constexpr const char* k_probe_hlsl = R"(
float4 VSMain(uint id : SV_VertexID) : SV_POSITION { return float4(id, 0.0, 0.0, 1.0); }
float4 PSMain() : SV_TARGET { return float4(1.0, 0.0, 0.0, 1.0); }
)";

uint64_t bytecode_hash_of(const Path& source)
{
    for (const ShaderRecord& record : ShaderCache::get().records())
    {
        if (record.loaded && record.source_path == source)
        {
            return record.bytecode_hash;
        }
    }
    return 0;
}

size_t blob_count(const Path& dir)
{
    size_t count = 0;
    for (const auto& file : Filesystem::directory_iterator(dir))
    {
        count += file.path().extension() == ".igsh" ? 1 : 0;
    }
    return count;
}

} // namespace

TEST_SUITE("ShaderCache")
{
    TEST_CASE("disk_loads_keep_the_bytecode_hash_and_remove_drops_every_variant")
    {
        IgnisTests::init_gpu();
        const Path dir    = IgnisTests::make_temp_dir("shader_cache");
        const Path source = dir / "probe.hlsl";
        BinaryWriter(source).write_bytes(k_probe_hlsl, std::strlen(k_probe_hlsl));

        ShaderCache& cache = ShaderCache::get();
        cache.clear_memory();
        cache.set_cache_root(dir);
        cache.set_engine_cache_root(dir);

        ShaderCompilerOptions vertex_only;
        vertex_only.stages[0] = {GRIShaderStage::Vertex};
        vertex_only.count     = 1;

        REQUIRE(cache.get_or_compile(source, GRIShaderStage::Vertex, vertex_only));
        const uint64_t compiled_hash = bytecode_hash_of(source);
        CHECK(compiled_hash != 0);

        cache.clear_memory();
        REQUIRE(cache.get_or_compile(source, GRIShaderStage::Vertex, vertex_only));
        CHECK(bytecode_hash_of(source) == compiled_hash);

        ShaderCompilerOptions variant = vertex_only;
        variant.defines               = {{"PROBE_VARIANT", "1"}};
        REQUIRE(cache.get_or_compile(source, GRIShaderStage::Vertex, variant));
        CHECK(blob_count(dir) == 2);

        // A variant that is only on disk must go too.
        cache.clear_memory();
        REQUIRE(cache.get_or_compile(source, GRIShaderStage::Vertex, vertex_only));
        cache.remove(source);
        CHECK(bytecode_hash_of(source) == 0);
        CHECK(blob_count(dir) == 0);

        cache.clear_memory();
    }
}
