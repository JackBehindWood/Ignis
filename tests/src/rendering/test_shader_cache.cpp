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

    TEST_CASE("each_entry_point_of_a_source_is_a_shader_of_its_own")
    {
        IgnisTests::init_gpu();
        const Path  dir    = IgnisTests::make_temp_dir("shader_cache_entries");
        const Path  source = dir / "entries.hlsl";
        const char* text   = R"(
RWBuffer<uint> g_out : register(u0);
[numthreads(1, 1, 1)] void CSFirst() { g_out[0] = 1; }
[numthreads(2, 1, 1)] void CSSecond() { g_out[0] = 2; }
)";
        BinaryWriter(source).write_bytes(text, std::strlen(text));

        ShaderCache& cache = ShaderCache::get();
        cache.clear_memory();
        cache.set_cache_root(dir);
        cache.set_engine_cache_root(dir);

        ShaderCompilerOptions first;
        first.stages[0]              = {GRIShaderStage::Compute, "CSFirst"};
        first.count                  = 1;
        ShaderCompilerOptions second = first;
        second.stages[0]             = {GRIShaderStage::Compute, "CSSecond"};

        const SharedPtr<RenderShader> one = cache.get_or_compile(source, GRIShaderStage::Compute, first);
        const SharedPtr<RenderShader> two = cache.get_or_compile(source, GRIShaderStage::Compute, second);
        REQUIRE(one);
        REQUIRE(two);
        CHECK(one != two);
        CHECK(blob_count(dir) == 2);
        cache.clear_memory();
    }

    TEST_CASE("the_source_decides_which_cache_a_shader_lands_in")
    {
        IgnisTests::init_gpu();
        const Path dir = IgnisTests::make_temp_dir("shader_cache_roots");
        Filesystem::create_directories(dir / "shaders" / "ibl");
        const Path engine_probe  = dir / "shaders" / "ibl" / "engine_probe.hlsl";
        const Path project_probe = dir / "project_probe.hlsl";
        BinaryWriter(engine_probe).write_bytes(k_probe_hlsl, std::strlen(k_probe_hlsl));
        BinaryWriter(project_probe).write_bytes(k_probe_hlsl, std::strlen(k_probe_hlsl));

        ShaderCache& cache = ShaderCache::get();
        cache.clear_memory();
        cache.set_engine_cache_root(dir / "engine_cache");
        cache.set_cache_root(dir / "project_cache");
        // A path with ".." in it, as the editor passes its shader directory.
        cache.add_engine_source_dir(dir / "shaders" / "ibl" / "..");

        ShaderCompilerOptions vertex_only;
        vertex_only.stages[0] = {GRIShaderStage::Vertex};
        vertex_only.count     = 1;

        REQUIRE(cache.get_or_compile(engine_probe, GRIShaderStage::Vertex, vertex_only));
        REQUIRE(cache.get_or_compile(String(k_probe_hlsl), "_roots", GRIShaderStage::Vertex, vertex_only));
        CHECK(blob_count(dir / "engine_cache") == 2);

        REQUIRE(cache.get_or_compile(project_probe, GRIShaderStage::Vertex, vertex_only));
        CHECK(blob_count(dir / "project_cache") == 1);

        CHECK(cache.clear_disk_cache() == 1);
        CHECK(blob_count(dir / "engine_cache") == 2);

        cache.remove(engine_probe);
        CHECK(blob_count(dir / "engine_cache") == 1);

        cache.clear_memory();
    }
}
