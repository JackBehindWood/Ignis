#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "IgnisBackend/spirv/HlslSpirvCompiler.h"

using namespace Ignis;

TEST_SUITE("ShaderSources")
{
    TEST_CASE("every_shader_compiles")
    {
        IgnisTests::init_log();

        const Path engine(IG_ENGINE_SHADERS_DIR);
        const Path editor = engine / ".." / ".." / "editor" / "resources" / "shaders";

        const std::pair<const char*, GRIShaderStage> entry_points[] = {{"VSMain", GRIShaderStage::Vertex},
                                                                       {"PSMain", GRIShaderStage::Pixel},
                                                                       {"CSMain", GRIShaderStage::Compute},
                                                                       {"CSPrefilter", GRIShaderStage::Compute}};

        HlslSpirvCompiler hlsl;
        hlsl.set_include_dirs({engine / "include"});

        uint32_t compiled = 0;
        for (const Path& root : {engine, editor})
        {
            for (const auto& file : Filesystem::recursive_directory_iterator(root))
            {
                const Path& path = file.path();
                if (path.extension() != ".hlsl" || path.parent_path().filename() == "include")
                {
                    continue;
                }
                const String source = BinaryReader(path).read_all_text();
                uint32_t     stages = 0;
                for (const auto& [entry_point, stage] : entry_points)
                {
                    if (source.find(String(entry_point) + "(") == String::npos)
                    {
                        continue;
                    }
                    INFO(path.string() << " " << entry_point);
                    CHECK_FALSE(hlsl.compile_to_binary(source, entry_point, stage, {}).empty());
                    ++stages;
                }
                INFO(path.string());
                CHECK(stages > 0);
                compiled += stages;
            }
        }
        CHECK(compiled > 0);
    }

    TEST_CASE("shaders_named_in_code_exist")
    {
        const Path engine(IG_ENGINE_SHADERS_DIR);
        for (const char* file :
             {"geometry/pbr.hlsl", "geometry/error.hlsl", "geometry/selection_mask.hlsl", "sky/sky.hlsl",
              "post/tonemap.hlsl", "compute/cull.hlsl", "ibl/preview.hlsl", "ibl/equirect_to_cube.hlsl",
              "ibl/irradiance.hlsl", "ibl/prefilter.hlsl", "ibl/brdf_lut.hlsl"})
        {
            INFO(file);
            CHECK(Filesystem::exists(engine / file));
        }
    }
}
