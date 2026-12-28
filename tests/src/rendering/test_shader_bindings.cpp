#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Shaders/ShaderCache.h"

using namespace Ignis;

namespace
{

bool declares_uniforms(const char* file, GRIShaderStage stage, StringView name)
{
    const auto shader = ShaderCache::get().get_or_compile(Path(IG_ENGINE_SHADERS_DIR) / file, stage);
    REQUIRE(shader);
    for (const ShaderResourceBinding& resource : shader->get_reflection().uniform_buffers)
    {
        if (resource.name == name)
        {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_SUITE("ShaderBindings")
{
    TEST_CASE("reflection_reports_the_names_the_source_declares")
    {
        IgnisTests::init_renderer();
        CHECK(declares_uniforms("geometry/pbr.hlsl", GRIShaderStage::Pixel, "g_frame"));
        CHECK(declares_uniforms("geometry/pbr.hlsl", GRIShaderStage::Pixel, "g_material"));
        CHECK(declares_uniforms("compute/cull.hlsl", GRIShaderStage::Compute, "g_cull"));
    }
}
