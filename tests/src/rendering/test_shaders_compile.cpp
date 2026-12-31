#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "IgnisBackend/spirv/HlslSpirvCompiler.h"
#include "Ignis/Rendering/Modules/DefaultModules.h"
#include "Ignis/Rendering/Modules/ModuleRegistry.h"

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
                                                                       {"CSPrefilter", GRIShaderStage::Compute},
                                                                       {"CSDepthBase", GRIShaderStage::Compute},
                                                                       {"CSDepthDown", GRIShaderStage::Compute},
                                                                       {"CSColourBase", GRIShaderStage::Compute},
                                                                       {"CSColourDown", GRIShaderStage::Compute},
                                                                       {"CSAmbientMarch", GRIShaderStage::Compute},
                                                                       {"CSAmbientUpsample", GRIShaderStage::Compute},
                                                                       {"CSDenoiseTemporal", GRIShaderStage::Compute},
                                                                       {"CSDenoiseSpatial", GRIShaderStage::Compute},
                                                                       {"CSReflectTrace", GRIShaderStage::Compute},
                                                                       {"CSReflectResolve", GRIShaderStage::Compute},
                                                                       {"CSReflectUpsample", GRIShaderStage::Compute},
                                                                       {"CSScreenDebug", GRIShaderStage::Compute},
                                                                       {"CSRays", GRIShaderStage::Compute},
                                                                       {"CSShow", GRIShaderStage::Compute},
                                                                       {"CSGenerate", GRIShaderStage::Compute},
                                                                       {"CSShadowRays", GRIShaderStage::Compute},
                                                                       {"CSShade", GRIShaderStage::Compute},
                                                                       {"CSBlend", GRIShaderStage::Compute},
                                                                       {"CSRelocate", GRIShaderStage::Compute},
                                                                       {"ClearMain", GRIShaderStage::Compute},
                                                                       {"PagesMain", GRIShaderStage::Compute},
                                                                       {"CandidatesMain", GRIShaderStage::Compute},
                                                                       {"AllocateMain", GRIShaderStage::Compute},
                                                                       {"CleanMain", GRIShaderStage::Compute},
                                                                       {"ResetMain", GRIShaderStage::Compute},
                                                                       {"CountMain", GRIShaderStage::Compute},
                                                                       {"PlaceMain", GRIShaderStage::Compute},
                                                                       {"FillMain", GRIShaderStage::Compute}};

        HlslSpirvCompiler hlsl;
        hlsl.set_include_dirs({engine / "include", engine});

        // A module's own shaders declare their resources at the registers it is handed.
        ModuleRegistry modules;
        register_default_modules(modules);
        const auto composed = modules.composition(engine);

        uint32_t compiled = 0;
        for (const Path& root : {engine, editor})
        {
            for (const auto& file : Filesystem::recursive_directory_iterator(root))
            {
                const Path& path = file.path();
                // Headers, and the files that answer a slot, which are named after it with a capital.
                if (path.extension() != ".hlsl" || path.parent_path().filename() == "include" ||
                    std::isupper(static_cast<unsigned char>(path.filename().string()[0])))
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
                    CHECK_FALSE(hlsl.compile_to_binary(source, entry_point, stage, composed).empty());
                    ++stages;
                }
                INFO(path.string());
                CHECK(stages > 0);
                compiled += stages;
            }
        }
        CHECK(compiled > 0);
    }

    // What a forward material and a deferred lighting pass both call.
    TEST_CASE("surface_shading_stands_apart_from_materials")
    {
        IgnisTests::init_log();

        constexpr const char* k_source = R"(
#include "Shading.hlsl"
float4 PSMain(float3 position : POSITION, float3 normal : NORMAL) : SV_TARGET
{
    SurfaceData surface = (SurfaceData)0;
    surface.world_pos   = position;
    surface.normal      = normal;
    float3 colour;
    if (material_debug_view(surface, colour))
    {
        return float4(colour, 1.0);
    }
    return float4(shade_surface(surface), 1.0);
}
)";
        HlslSpirvCompiler     hlsl;
        hlsl.set_include_dirs({Path(IG_ENGINE_SHADERS_DIR) / "include", IG_ENGINE_SHADERS_DIR});
        CHECK_FALSE(hlsl.compile_to_binary(k_source, "PSMain", GRIShaderStage::Pixel, {}).empty());
    }

    TEST_CASE("shaders_named_in_code_exist")
    {
        const Path engine(IG_ENGINE_SHADERS_DIR);
        for (const char* file :
             {"geometry/pbr.hlsl", "geometry/error.hlsl", "geometry/selection_mask.hlsl", "sky/sky.hlsl",
              "post/develop.hlsl", "post/output.hlsl", "compute/cull.hlsl", "ibl/preview.hlsl",
              "ibl/equirect_to_cube.hlsl", "ibl/irradiance.hlsl", "ibl/prefilter.hlsl", "ibl/brdf_lut.hlsl"})
        {
            INFO(file);
            CHECK(Filesystem::exists(engine / file));
        }
    }
}
