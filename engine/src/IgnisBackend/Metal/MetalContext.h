#pragma once

#include <Ignis/Rendering/GRI/GRI.h>
#include <Ignis/Rendering/GRI/GRIContext.h>
#include <Ignis/Rendering/GRI/GRIBindingTracker.h>
#include "MetalDevice.h"
#include "MetalStateCache.h"
#include "MetalCommandEncoder.h"
#include "MetalCommandBuffer.h"
#include "MetalBindlessArray.h"

#include <Metal/Metal.hpp>

namespace Ignis
{
class MetalCommandContext : public GRICommandContext
{
private:
    MetalDevice&                m_device;
    MetalStateCache             m_state_cache;
    MetalCommandBuffer*         m_command_buffer;
    MetalViewport*              m_active_viewport;
    MetalRenderCommandEncoder*  m_render_encoder;
    MetalComputeCommandEncoder* m_compute_encoder;
    MTL::Size                   m_active_threadgroup_size;
    MTL::SamplerState*          m_default_sampler;
    GRIBindingTracker           m_bindings;
    void                        check_bindings() const;
    MetalBindlessArray          m_bindless_array;
    MTL::ComputePipelineState*  m_trace_pipeline = nullptr; // built on first use

    struct Frame
    {
        MTL::CommandBuffer*       buffer  = nullptr; // retained
        MTL::CounterSampleBuffer* samples = nullptr; // two timestamps per encoder; null when unsupported
        Vector<GRIPassTiming>     passes;            // the time is filled in when the frame retires
        Vector<GRIPassTiming>     isolated;          // passes already run on buffers of their own
    };

    static constexpr uint32_t k_max_timed_encoders = 64;

    Vector<Frame>                     m_in_flight; // oldest first
    Frame                             m_frame;     // the one being encoded
    Vector<MTL::CounterSampleBuffer*> m_free_samples;
    MTL::CounterSet*                  m_timestamps = nullptr;
    MTL::Timestamp                    m_cpu_epoch  = 0;
    MTL::Timestamp                    m_gpu_epoch  = 0;
    String                            m_group;
    String                            m_event;
    Vector<GRIPassTiming>             m_pass_timings;
    float                             m_frame_milliseconds = 0.0f;
    bool                              m_isolate_next       = false;
    bool                              m_isolate            = false;
    uint32_t                          m_group_depth        = 0;

    MTL::CounterSampleBuffer* acquire_samples();
    // Returns the index of the new encoder's first timestamp, or -1 when it is not timed.
    int32_t time_encoder();
    void    retire(Frame& frame);
    void    open_compute_encoder();
    void    submit_isolated_pass();

    void end_render_encoder()
    {
        if (!m_render_encoder)
        {
            return;
        }
        delete m_render_encoder;
        m_render_encoder = nullptr;
    }

    void end_compute_encoder()
    {
        if (!m_compute_encoder)
        {
            return;
        }
        delete m_compute_encoder;
        m_compute_encoder = nullptr;
    }

public:
    MetalCommandContext(MetalDevice& device);
    virtual ~MetalCommandContext() = default;

    virtual void begin_frame() override;
    virtual void end_frame() override;

    void wait_for_frames(uint32_t max_pending);

    const Vector<GRIPassTiming>& get_pass_timings() const
    {
        return m_pass_timings;
    }

    float get_frame_milliseconds() const
    {
        return m_frame_milliseconds;
    }

    void set_isolated_pass_timing(bool isolated)
    {
        m_isolate_next = isolated;
    }
    bool is_isolated_pass_timing() const
    {
        return m_isolate_next;
    }

    virtual void push_debug_group(const char* name) override;
    virtual void pop_debug_group() override;
    virtual void set_pass_event(const char* path) override;

    virtual void begin_drawing_viewport(GRIViewport* viewport, GRITexture2D* render_target) override;

    virtual void set_render_targets(uint32_t num_render_targets, const GRIRenderTargetView* render_targets,
                                    const GRIDepthRenderTargetView* depth_stencil_target) override;
    virtual void set_render_targets_and_clear(const GRIRenderTargetsInfo& info) override;

    virtual void begin_render_pass(const GRIRenderPassInfo& info, const Vector<GRIBuffer*>& storage_buffers,
                                   const Vector<GRITexture2D*>& storage_textures) override;
    virtual void end_render_pass() override;

    virtual void begin_compute_pass(const Vector<GRIBuffer*>&    storage_bufs,
                                    const Vector<GRITexture2D*>& storage_textures) override;
    virtual void end_compute_pass() override;

    virtual void set_vertex_buffer(GRIBuffer* buffer, uint32_t offset, uint32_t buffer_index) override;
    virtual void set_index_buffer(GRIBuffer* buffer, GRIIndexFormat format, uint32_t offset) override;
    virtual void set_uniform_buffer(GRIBuffer* buffer, GRIBinding slot, GRIShaderStage stage, uint32_t offset) override;

    virtual void set_texture(GRITexture2D* texture, GRIBinding slot, GRIShaderStage stage) override;

    virtual void set_graphics_pipeline_state(GRIPipelineState* pipeline_state) override;
    virtual void draw_primitives(uint32_t vertex_count, uint32_t first_vertex) override;
    virtual void set_viewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height) override;
    virtual void set_front_face(bool ccw) override;
    virtual void set_depth_bias(float constant, float slope, bool clamp_depth) override;
    virtual void draw_indexed_primitives(uint32_t index_count, uint32_t first_index, int32_t vertex_offset) override;
    virtual void draw_indexed_primitives_instanced(uint32_t index_count, uint32_t instance_count,
                                                   uint32_t base_instance, uint32_t first_index,
                                                   int32_t vertex_offset) override;

    virtual void set_compute_pipeline_state(GRIComputePipelineState* pso) override;
    virtual void set_storage_buffer(GRIBuffer* buffer, GRIBinding slot, GRIShaderStage stage, uint32_t offset) override;
    virtual void set_storage_texture(GRITexture2D* texture, GRIBinding slot, uint32_t mip_level = 0,
                                     uint32_t array_slice = 0) override;
    virtual void set_compute_sampler(GRISamplerState* sampler, GRIBinding slot) override;
    virtual void dispatch(uint32_t x, uint32_t y, uint32_t z) override;
    virtual void dispatch_indirect(GRIBuffer* args_buf, uint32_t byte_offset) override;
    virtual void trace_rays(GRIAccelerationStructure* scene, GRIBuffer* rays, GRIBuffer* hits, uint32_t count) override;
    virtual void draw_indexed_primitives_indirect(GRIBuffer* args_buf, uint32_t byte_offset) override;
    virtual void memory_barrier(GRIResource* resource, GRIAccessFlags old_access, GRIAccessFlags new_access) override;

    void     init_bindless_array(MTL::Function* ps_function);
    uint32_t register_bindless_texture(GRITexture2DPtr texture);
    void     unregister_bindless_texture(uint32_t index);

    inline MTL::CommandBuffer* get_current_command_buffer() const
    {
        return m_command_buffer ? m_command_buffer->get_buffer() : nullptr;
    }
    inline MetalViewport* get_active_viewport() const
    {
        return m_active_viewport;
    }
};
} // namespace Ignis
