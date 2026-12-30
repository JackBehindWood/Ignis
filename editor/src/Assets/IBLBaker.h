#pragma once

#include <Ignis/Rendering/Core/PipelineEntry.h>

#include <Ignis.h>
#include <Ignis/Rendering/GRI/GRIDefinitions.h>
#include <Ignis/Rendering/GRI/GRICommandList.h>
#include <Ignis/Rendering/Core/FrameUniformAllocator.h>

namespace Ignis
{

struct IBLBakeResult
{
    GRITexture2DPtr    env_cube;        // 1024×1024×6 RGBA16F
    GRITexture2DPtr    irradiance_cube; // 32×32×6 RGBA16F
    GRITexture2DPtr    prefilter_cube;  // 256×256×6 RGBA16F, 5 mips
    GRITexture2DPtr    brdf_lut;        // 512×512 RG16F 2D
    Optional<PhotoSun> sun;             // painted out of the light maps
};

inline constexpr uint32_t k_environment_size = 512;
inline constexpr uint32_t k_irradiance_size  = 32;
inline constexpr uint32_t k_prefilter_size   = 256;
inline constexpr uint32_t k_prefilter_mips   = 5;
inline constexpr uint32_t k_brdf_lut_size    = 512;

class IBLBaker
{
public:
    void init(const Path& engine_shaders);

    // With `sunless`, the picture's sun lights nothing: it is drawn, and reported for a light to stand in.
    IBLBakeResult   bake_environment(const Path& equirect_hdr_path, bool sunless = false);
    IBLBakeResult   bake_environment(const float* rgba, uint32_t width, uint32_t height);
    GRITexture2DPtr bake_brdf_lut();

private:
    SharedPtr<ComputePipelineEntry> compile_compute(const Path& hlsl_path, const char* entry);

    struct FaceParams
    {
        const ComputePipelineEntry* pipeline = nullptr;
        GRIBuffer*                  input_buf; // null for brdf_lut (no UBO slot 8)
        const char*                 input_name = nullptr;
        GRITexture2D*               input_tex; // t0 — full texture or null
        GRITexture2D*               output;    // u1 — cubemap being written
        uint32_t                    face;
        uint32_t                    mip;
        uint32_t                    mip_size;
        uint32_t                    params_size; // bytes to upload to UBO
        const void*                 params_data;
    };

    void dispatch_face(GRICommandList& cmd, const FaceParams& p);

    SharedPtr<ComputePipelineEntry> m_equirect_pso;
    SharedPtr<ComputePipelineEntry> m_irradiance_pso;
    SharedPtr<ComputePipelineEntry> m_prefilter_pso;
    SharedPtr<ComputePipelineEntry> m_brdf_pso;
    GRISamplerStatePtr              m_sampler;
    GRIBufferPtr                    m_null_space0_buf;
    FrameUniformAllocator           m_uniform_alloc;
};

} // namespace Ignis
