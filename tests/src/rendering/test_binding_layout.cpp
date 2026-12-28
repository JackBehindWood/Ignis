#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "IgnisBackend/spirv/HlslSpirvCompiler.h"
#include "IgnisBackend/spirv/SpirvCompiler.h"

using namespace Ignis;

namespace
{

struct CompiledStage
{
    String       msl;
    Vector<Path> included_files;
};

CompiledStage compile_to_msl(const char* file, const char* entry_point, GRIShaderStage stage,
                             const Vector<Pair<String, String>>& defines = {})
{
    IgnisTests::init_log();

    const Path   shaders(IG_ENGINE_SHADERS_DIR);
    BinaryReader reader(shaders / file);
    REQUIRE(reader.is_open());

    HlslSpirvCompiler hlsl;
    hlsl.set_include_dirs({shaders / "include"});
    const Vector<uint32_t> spirv = hlsl.compile_to_binary(reader.read_all_text(), entry_point, stage, defines);
    REQUIRE_FALSE(spirv.empty());

    UniquePtr<SpirvCompiler> msl = SpirvCompiler::create(ShaderTarget::Metal_MSL);
    return {msl->compile_from_binary(spirv.data(), static_cast<uint32_t>(spirv.size()), stage),
            hlsl.get_included_files()};
}

bool contains(const String& text, const char* fragment)
{
    return text.find(fragment) != String::npos;
}

} // namespace

TEST_SUITE("BindingLayout")
{
    TEST_CASE("pbr_pixel_stage")
    {
        for (const char* masked : {"0", "1"})
        {
            const String msl =
                compile_to_msl("geometry/pbr.hlsl", "PSMain", GRIShaderStage::Pixel, {{"IG_MASKED", masked}}).msl;
            CHECK_FALSE(contains(msl, "Overlapping binding"));
            CHECK(contains(msl, "g_material_textures [[id(0)]]"));
            CHECK(contains(msl, "spvDescriptorSet0 [[buffer(0)]]"));
            CHECK(contains(msl, "g_frame [[buffer(1)]]"));
            CHECK(contains(msl, "g_material [[buffer(3)]]"));
            CHECK(contains(msl, "g_lights [[buffer(8)]]"));
            CHECK(contains(msl, "g_light_clusters [[buffer(9)]]"));
            CHECK(contains(msl, "g_irradiance_cube [[texture(0)]]"));
            CHECK(contains(msl, "g_prefilter_cube [[texture(1)]]"));
            CHECK(contains(msl, "g_brdf_lut [[texture(2)]]"));
            CHECK(contains(msl, "g_ltc_matrix [[texture(5)]]"));
            CHECK(contains(msl, "g_ltc_amplitude [[texture(6)]]"));
            CHECK(contains(msl, "constexpr sampler g_material_sampler"));
            CHECK(contains(msl, "constexpr sampler g_ibl_sampler"));
            CHECK_FALSE(contains(msl, "[[sampler("));
        }
    }

    TEST_CASE("pbr_vertex_stage_storage_buffers")
    {
        const String msl = compile_to_msl("geometry/pbr.hlsl", "VSMain", GRIShaderStage::Vertex).msl;
        CHECK(contains(msl, "g_frame [[buffer(1)]]"));
        CHECK(contains(msl, "g_instances [[buffer(27)]]"));
        CHECK(contains(msl, "g_visible_indices [[buffer(28)]]"));
    }

    TEST_CASE("system_shaders_have_no_overlapping_bindings")
    {
        const String tonemap = compile_to_msl("post/tonemap.hlsl", "PSMain", GRIShaderStage::Pixel).msl;
        CHECK_FALSE(contains(tonemap, "Overlapping binding"));
        CHECK(contains(tonemap, "g_hdr [[texture(0)]]"));
        CHECK(contains(tonemap, "g_sampler [[sampler(0)]]"));
        CHECK_FALSE(contains(compile_to_msl("compute/cull.hlsl", "CSMain", GRIShaderStage::Compute).msl,
                             "Overlapping binding"));
    }

    TEST_CASE("sky_binds_its_cube_and_camera")
    {
        const String msl = compile_to_msl("sky/sky.hlsl", "PSMain", GRIShaderStage::Pixel, {{"IG_ENCODE", "0"}}).msl;
        CHECK_FALSE(contains(msl, "Overlapping binding"));
        CHECK(contains(msl, "g_sky [[texture(0)]]"));
        CHECK(contains(msl, "g_sampler [[sampler(0)]]"));
        CHECK(contains(msl, "g_camera [[buffer(1)]]"));
    }

    TEST_CASE("environment_preview_binds_its_cube_and_params")
    {
        const String msl = compile_to_msl("ibl/preview.hlsl", "PSMain", GRIShaderStage::Pixel).msl;
        CHECK_FALSE(contains(msl, "Overlapping binding"));
        CHECK(contains(msl, "g_cube [[texture(0)]]"));
        CHECK(contains(msl, "constexpr sampler g_ibl_sampler"));
        CHECK(contains(msl, "mip_filter::linear"));
        CHECK(contains(msl, "g_params [[buffer(1)]]"));
    }

    TEST_CASE("tonemap_passthrough_keeps_the_same_bindings")
    {
        const String msl =
            compile_to_msl("post/tonemap.hlsl", "PSMain", GRIShaderStage::Pixel, {{"IG_PASSTHROUGH", "1"}}).msl;
        CHECK_FALSE(contains(msl, "Overlapping binding"));
        CHECK(contains(msl, "g_hdr [[texture(0)]]"));
        CHECK(contains(msl, "g_sampler [[sampler(0)]]"));
    }

    TEST_CASE("only_the_material_sampler_is_anisotropic")
    {
        const String msl =
            compile_to_msl("geometry/pbr.hlsl", "PSMain", GRIShaderStage::Pixel, {{"IG_MASKED", "0"}}).msl;
        const size_t material = msl.find("constexpr sampler g_material_sampler");
        const size_t ibl      = msl.find("constexpr sampler g_ibl_sampler");
        REQUIRE(material != String::npos);
        REQUIRE(ibl != String::npos);
        CHECK(msl.substr(material, msl.find(';', material) - material).find("max_anisotropy(8)") != String::npos);
        CHECK(msl.substr(ibl, msl.find(';', ibl) - ibl).find("max_anisotropy") == String::npos);
    }

    TEST_CASE("includes_are_reported_as_dependencies")
    {
        const Vector<Path> files = compile_to_msl("geometry/pbr.hlsl", "PSMain", GRIShaderStage::Pixel).included_files;
        for (const char* expected : {"Ignis.hlsl", "Bindings.hlsl", "BRDF.hlsl"})
        {
            CHECK(std::any_of(files.begin(), files.end(),
                              [expected](const Path& p) { return p.filename() == expected; }));
        }
    }
}
