#include "igpch.h"
#include "doctest/doctest.h"
#include "../support/gpu.h"
#include "Ignis/Rendering/Pipeline/FrameData.h"
#include "IgnisBackend/spirv/HlslSpirvCompiler.h"

#include <spirv_cross.hpp>

using namespace Ignis;

// The structs the CPU writes byte for byte must sit where the compiled shader reads them.
namespace
{

struct Member
{
    String name;
    size_t offset;

    bool operator==(const Member&) const = default;
};

doctest::String toString(const Member& m)
{
    return (m.name + "@" + std::to_string(m.offset)).c_str();
}

#define MEMBER(type, name)                                                                                             \
    Member                                                                                                             \
    {                                                                                                                  \
        #name, offsetof(type, name)                                                                                    \
    }

Vector<Member> members_of(const spirv_cross::Compiler& compiler, const spirv_cross::SPIRType& type)
{
    Vector<Member> members;
    for (uint32_t i = 0; i < static_cast<uint32_t>(type.member_types.size()); ++i)
    {
        members.push_back({compiler.get_member_name(type.self, i),
                           compiler.get_member_decoration(type.self, i, spv::DecorationOffset)});
    }
    return members;
}

Vector<uint32_t> compile_probe()
{
    IgnisTests::init_log();
    constexpr const char* k_source = R"(
#include "Bindings.hlsl"
float4 PSMain() : SV_TARGET
{
    return mul(g_frame.shadow_views[0].view_projection, float4(g_lights[0].position, g_frame.cascade_ends.x));
}
)";
    HlslSpirvCompiler     hlsl;
    hlsl.set_include_dirs({Path(IG_ENGINE_SHADERS_DIR) / "include"});
    return hlsl.compile_to_binary(k_source, "PSMain", GRIShaderStage::Pixel, {});
}

} // namespace

TEST_SUITE("ShaderLayout")
{
    TEST_CASE("frame_uniforms_match_the_cpu_struct")
    {
        const Vector<uint32_t> spirv = compile_probe();
        REQUIRE_FALSE(spirv.empty());
        const spirv_cross::Compiler compiler(spirv.data(), spirv.size());

        const auto resources = compiler.get_shader_resources();
        REQUIRE(resources.uniform_buffers.size() == 1);
        const auto& frame = compiler.get_type(resources.uniform_buffers[0].base_type_id);

        const Vector<Member> expected = {
            MEMBER(GPUFrameData, view_projection),
            MEMBER(GPUFrameData, camera_world_pos),
            MEMBER(GPUFrameData, pre_exposure),
            MEMBER(GPUFrameData, num_directional_lights),
            MEMBER(GPUFrameData, num_punctual_lights),
            MEMBER(GPUFrameData, debug_mode),
            MEMBER(GPUFrameData, encode_output),
            MEMBER(GPUFrameData, exposure),
            MEMBER(GPUFrameData, sample_count),
            MEMBER(GPUFrameData, sky_rotation),
            MEMBER(GPUFrameData, cascade_ends),
            MEMBER(GPUFrameData, camera_forward),
            MEMBER(GPUFrameData, num_cascades),
            MEMBER(GPUFrameData, cluster_depth_plane),
            MEMBER(GPUFrameData, cluster_params),
            MEMBER(GPUFrameData, shadow_views),
            MEMBER(GPUFrameData, cluster_view_projection),
            MEMBER(GPUFrameData, mip_bias),
            MEMBER(GPUFrameData, sky_scale),
            MEMBER(GPUFrameData, screen_direct_occlusion),
            Member{"frame_pad0", offsetof(GPUFrameData, frame_pad)},
            Member{"frame_pad1", offsetof(GPUFrameData, frame_pad) + 4},
            Member{"frame_pad2", offsetof(GPUFrameData, frame_pad) + 8},
        };
        CHECK(members_of(compiler, frame) == expected);
        CHECK(compiler.get_declared_struct_size(frame) == sizeof(GPUFrameData));

        const uint32_t views = static_cast<uint32_t>(expected.size() - 8);
        CHECK(compiler.type_struct_member_array_stride(frame, views) == sizeof(GPUShadowView));
        const Vector<Member> view = {MEMBER(GPUShadowView, view_projection), MEMBER(GPUShadowView, atlas_rect),
                                     MEMBER(GPUShadowView, params)};
        CHECK(members_of(compiler, compiler.get_type(frame.member_types[views])) == view);
    }

    TEST_CASE("light_data_matches_the_cpu_struct")
    {
        const Vector<uint32_t> spirv = compile_probe();
        REQUIRE_FALSE(spirv.empty());
        const spirv_cross::Compiler compiler(spirv.data(), spirv.size());

        const auto resources = compiler.get_shader_resources();
        REQUIRE(resources.storage_buffers.size() == 1);
        const auto& buffer = compiler.get_type(resources.storage_buffers[0].base_type_id);
        CHECK(compiler.type_struct_member_array_stride(buffer, 0) == sizeof(GPULightData));

        const Vector<Member> expected = {
            MEMBER(GPULightData, position),    MEMBER(GPULightData, radius),       MEMBER(GPULightData, color),
            MEMBER(GPULightData, intensity),   MEMBER(GPULightData, direction),    MEMBER(GPULightData, shadow_index),
            MEMBER(GPULightData, angle_scale), MEMBER(GPULightData, angle_offset), MEMBER(GPULightData, edge_z),
            MEMBER(GPULightData, type),
        };
        CHECK(members_of(compiler, compiler.get_type(buffer.member_types[0])) == expected);
    }
}
