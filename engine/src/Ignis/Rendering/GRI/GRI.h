#pragma once

#include "GRIResource.h"
#include "GRIRayTracing.h"

namespace Ignis
{
struct GRIPassTiming
{
    String name;
    float  milliseconds = 0.0f;
    String event; // the scopes the pass was recorded in, "Outer/Inner"
};

class GRI
{
public:
    static GRI* create(GRIRenderAPI api);

    virtual ~GRI() = default;

    virtual void init()     = 0;
    virtual void shutdown() = 0;

    virtual GRIRenderAPI       get_api() const = 0;
    virtual GRICommandContext* get_context()   = 0;

    // Blocks until at most max_pending submitted frames are still running on the GPU.
    virtual void wait_for_frames(uint32_t max_pending) = 0;

    // GPU time per pass of the latest finished frame; empty when the device cannot sample it.
    virtual const Vector<GRIPassTiming>& get_pass_timings() const = 0;

    // GPU time of the latest finished frame as a whole. Per pass times overlap and do not add up to it.
    virtual float get_frame_milliseconds() const = 0;

    // Submits and waits for every pass on its own, so that its time is its own. Far slower: for measuring. Takes
    // effect from the next frame.
    virtual void set_isolated_pass_timing(bool isolated) = 0;
    virtual bool is_isolated_pass_timing() const         = 0;

    virtual GRITexture2DPtr create_texture2d(const GRITexture2DDesc& desc) = 0;
    virtual GRITexture2DPtr create_cubemap(const GRITexture2DDesc& desc)   = 0;
    virtual GRIViewportPtr  create_viewport(const GRIViewportDesc& desc)   = 0;

    // Fills every level below mip 0 from mip 0; sRGB formats are filtered in linear space.
    virtual void generate_mips(GRITexture2D* tex) = 0;

    // Replaces one face and mip; `size` is that subresource's tightly packed byte count.
    virtual void update_texture(GRITexture2D* tex, uint32_t face, uint32_t mip, const void* data, size_t size) = 0;

    virtual void resize_viewport(GRIViewport* viewport, uint32_t width, uint32_t height) = 0;

    virtual GRITexture2D* get_viewport_depth_texture(GRIViewport* viewport) = 0;

    virtual GRIVertexShaderPtr         create_vertex_shader(const GRIShaderDesc& desc)                        = 0;
    virtual GRIPixelShaderPtr          create_pixel_shader(const GRIShaderDesc& desc)                         = 0;
    virtual GRIComputeShaderPtr        create_compute_shader(const GRIShaderDesc& desc)                       = 0;
    virtual GRIPipelineStatePtr        create_graphics_pipeline_state(const GRIPipelineStateDesc& desc)       = 0;
    virtual GRIComputePipelineStatePtr create_compute_pipeline_state(const GRIComputePipelineStateDesc& desc) = 0;

    virtual GRIBufferPtr create_buffer(const GRIBufferDesc& desc, const void* initial_data = nullptr)           = 0;
    virtual void         update_buffer(GRIBuffer* buffer, const void* data, uint32_t size, uint32_t offset = 0) = 0;
    // From a CPU visible buffer, as it is now: the caller reads only what the GPU has finished writing.
    virtual void read_buffer(GRIBuffer* buffer, void* out, uint32_t size, uint32_t offset = 0) = 0;

    virtual GRISamplerStatePtr create_sampler_state(const GRISamplerDesc& desc) = 0;

    // Ray tracing. Both builds wait for the GPU; null where the backend or device cannot trace.
    virtual GRIAccelerationStructurePtr create_mesh_acceleration_structure(const GRIMeshGeometry& /*geometry*/)
    {
        return nullptr;
    }
    virtual GRIAccelerationStructurePtr create_ray_scene(const Vector<GRIRayInstance>& /*instances*/)
    {
        return nullptr;
    }

    // Synchronous GPU→CPU readback. Creates a dedicated blit command buffer, copies face/mip of
    // tex to a shared-mode staging buffer, commits, waits until completed, then memcpy to out.
    virtual void read_texture_sync(GRITexture2D* tex, uint32_t face, uint32_t mip, Vector<uint8_t>& out) = 0;

    // Evict a compiled shader function from the backend cache keyed by the fnv1a hash of its
    // bytecode. Called from ShaderCache::remove() to prevent stale MTL::Function* reuse on hot-reload.
    virtual void invalidate_compiled_shader(uint64_t bytecode_hash)
    {
    }

    // Initialize the bindless texture array argument encoder from a compiled PBR pixel shader.
    // Must be called once after the PBR shader is ready, before register_bindless_texture.
    // No-op on non-Metal backends.
    virtual void init_bindless_array(GRIShader* /*ps*/)
    {
    }

    // Register a texture in the global bindless array.
    // Returns the bindless slot index for use in PBRMaterialParams.
    // No-op on non-Metal backends — returns 0.
    // Frees a slot for reuse. Nothing may sample it afterwards.
    virtual void unregister_bindless_texture(uint32_t /*index*/)
    {
    }

    virtual uint32_t register_bindless_texture(GRITexture2DPtr /*texture*/)
    {
        return 0;
    }
};

} // namespace Ignis
