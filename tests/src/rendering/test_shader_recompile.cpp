#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

using namespace Ignis;

namespace
{

String probe_source(const char* body, const char* declarations = "")
{
    return String(declarations) +
           "float4 VSMain(uint id : SV_VertexID) : SV_POSITION { return float4(id, 0.0, 0.0, 1.0); }\n"
           "float4 PSMain() : SV_TARGET { return " +
           body + "; }\n";
}

void write_source(const Path& path, const String& text)
{
    BinaryWriter(path).write_bytes(text.data(), text.size());
}

ShaderRecord record_of(const Path& source, GRIShaderStage stage)
{
    for (ShaderRecord& record : ShaderCache::get().records())
    {
        if (record.source_path == source && record.stage == stage)
        {
            return record;
        }
    }
    return {};
}

} // namespace

TEST_SUITE("ShaderRecompile")
{
    TEST_CASE("recompile_swaps_pipelines_and_a_bad_edit_keeps_the_old_ones")
    {
        IgnisTests::init_gpu();
        const Path dir    = IgnisTests::make_temp_dir("shader_recompile");
        const Path source = dir / "probe.hlsl";
        write_source(source, probe_source("float4(1.0, 0.0, 0.0, 1.0)"));

        ShaderCache& cache = ShaderCache::get();
        cache.clear_memory();
        cache.set_cache_root(dir);
        cache.set_engine_cache_root(dir);

        SharedPtr<RenderShader> vs = cache.get_or_compile(source, GRIShaderStage::Vertex);
        SharedPtr<RenderShader> ps = cache.get_or_compile(source, GRIShaderStage::Pixel);
        REQUIRE(vs);
        REQUIRE(ps);
        SharedPtr<Material> material = Renderer::get_material_factory().get_or_create(
            vs, ps, "", RenderTargetLayout::single(GRIPixelFormat::BGRA8Unorm, GRIPixelFormat::Depth32Float));
        // Held so the old pipeline's address cannot be handed out again.
        const GRIPipelineState* before      = material->get_pipeline_state();
        const uint64_t          before_hash = record_of(source, GRIShaderStage::Pixel).bytecode_hash;
        REQUIRE(before);

        write_source(source, probe_source("float4(0.0, 1.0, 0.0, 1.0)"));
        CHECK(record_of(source, GRIShaderStage::Pixel).state == ShaderState::Stale);
        REQUIRE(Renderer::recompile_shader(source));
        CHECK(material->get_pixel_shader() == ps.get());
        CHECK(record_of(source, GRIShaderStage::Pixel).bytecode_hash != before_hash);
        CHECK(record_of(source, GRIShaderStage::Pixel).state == ShaderState::Ready);

        const GRIPipelineState* good      = material->get_pipeline_state();
        const uint64_t          good_hash = record_of(source, GRIShaderStage::Pixel).bytecode_hash;

        write_source(source, probe_source("this is not hlsl"));
        CHECK_FALSE(Renderer::recompile_shader(source));
        CHECK(material->get_pipeline_state() == good);
        CHECK(record_of(source, GRIShaderStage::Pixel).state == ShaderState::Failed);
        CHECK_FALSE(record_of(source, GRIShaderStage::Pixel).last_error.empty());
        CHECK(cache.get_or_compile(source, GRIShaderStage::Pixel).get() == ps.get());

        write_source(source, probe_source("tint", "cbuffer Extra : register(b7) { float4 tint; };\n"));
        CHECK_FALSE(Renderer::recompile_shader(source));
        CHECK(record_of(source, GRIShaderStage::Pixel).bytecode_hash == good_hash);
        CHECK(record_of(source, GRIShaderStage::Pixel).last_error.find("binding") != String::npos);

        Renderer::get_material_factory().clear();
        cache.clear_memory();
    }

    TEST_CASE("records_list_blobs_on_disk_and_only_a_project_cache_is_cleared")
    {
        IgnisTests::init_gpu();
        const Path dir    = IgnisTests::make_temp_dir("shader_records");
        const Path source = dir / "probe.hlsl";
        write_source(source, probe_source("float4(1.0, 0.0, 0.0, 1.0)"));

        ShaderCache& cache = ShaderCache::get();
        cache.clear_memory();
        cache.set_cache_root(dir / "project");
        cache.set_engine_cache_root(dir / "engine");

        ShaderCompilerOptions variant;
        variant.stages[0] = {GRIShaderStage::Vertex};
        variant.count     = 1;
        variant.defines   = {{"PROBE_VARIANT", "1"}};
        REQUIRE(cache.get_or_compile(source, GRIShaderStage::Vertex, variant));
        cache.clear_memory();

        const ShaderRecord on_disk = record_of(source, GRIShaderStage::Vertex);
        CHECK_FALSE(on_disk.loaded);
        CHECK(on_disk.origin == ShaderOrigin::ProjectCache);
        CHECK(on_disk.disk_size > 0);
        REQUIRE(on_disk.defines.size() == 1);
        CHECK(on_disk.defines[0].first == "PROBE_VARIANT");

        cache.set_cache_root(dir / "engine");
        CHECK(cache.clear_disk_cache() == 0);
        cache.set_cache_root(dir / "project");
        CHECK(cache.clear_disk_cache() == 1);
    }
}
