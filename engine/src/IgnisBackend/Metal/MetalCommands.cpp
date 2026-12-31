#include "igpch.h"
#include "MetalContext.h"
#include "MetalCommandBuffer.h"
#include "MetalResource.h"

#include <Metal/Metal.hpp>
#include <QuartzCore/CAMetalLayer.hpp>

namespace Ignis
{
namespace
{
float gpu_milliseconds(const MTL::CommandBuffer& buffer)
{
    return static_cast<float>((buffer.GPUEndTime() - buffer.GPUStartTime()) * 1000.0);
}
} // namespace

MetalCommandContext::MetalCommandContext(MetalDevice& device)
    : m_device(device),
      m_state_cache(device),
      m_command_buffer(nullptr),
      m_active_viewport(nullptr),
      m_render_encoder(nullptr),
      m_compute_encoder(nullptr),
      m_active_threadgroup_size{1, 1, 1},
      m_default_sampler(nullptr)
{
    MTL::SamplerDescriptor* sd = MTL::SamplerDescriptor::alloc()->init();
    sd->setMinFilter(MTL::SamplerMinMagFilterLinear);
    sd->setMagFilter(MTL::SamplerMinMagFilterLinear);
    sd->setSAddressMode(MTL::SamplerAddressModeRepeat);
    sd->setTAddressMode(MTL::SamplerAddressModeRepeat);
    m_default_sampler = device.get_device()->newSamplerState(sd);
    sd->release();

    NS::Array* sets = device.get_device()->counterSets();
    for (NS::UInteger i = 0; sets && i < sets->count(); ++i)
    {
        auto* set = sets->object<MTL::CounterSet>(i);
        if (set->name()->isEqualToString(MTL::CommonCounterSetTimestamp) &&
            device.get_device()->supportsCounterSampling(MTL::CounterSamplingPointAtStageBoundary))
        {
            m_timestamps = set;
        }
    }
    device.get_device()->sampleTimestamps(&m_cpu_epoch, &m_gpu_epoch);
}

MTL::CounterSampleBuffer* MetalCommandContext::acquire_samples()
{
    if (!m_free_samples.empty())
    {
        MTL::CounterSampleBuffer* samples = m_free_samples.back();
        m_free_samples.pop_back();
        return samples;
    }
    if (!m_timestamps)
    {
        return nullptr;
    }

    MTL::CounterSampleBufferDescriptor* desc = MTL::CounterSampleBufferDescriptor::alloc()->init();
    desc->setCounterSet(m_timestamps);
    desc->setStorageMode(MTL::StorageModeShared);
    desc->setSampleCount(k_max_timed_encoders * 2);
    NS::Error*                error   = nullptr;
    MTL::CounterSampleBuffer* samples = m_device.get_device()->newCounterSampleBuffer(desc, &error);
    desc->release();
    return samples;
}

int32_t MetalCommandContext::time_encoder()
{
    if (!m_frame.samples || m_frame.passes.size() >= k_max_timed_encoders)
    {
        return -1;
    }
    m_frame.passes.push_back({m_group, 0.0f, m_event});
    return static_cast<int32_t>(m_frame.passes.size() - 1) * 2;
}

void MetalCommandContext::retire(Frame& frame)
{
    if (frame.samples && !frame.passes.empty())
    {
        MTL::Timestamp cpu = 0;
        MTL::Timestamp gpu = 0;
        m_device.get_device()->sampleTimestamps(&cpu, &gpu);
        const double ns_per_tick =
            gpu > m_gpu_epoch ? static_cast<double>(cpu - m_cpu_epoch) / static_cast<double>(gpu - m_gpu_epoch) : 1.0;

        const NS::Data* data = frame.samples->resolveCounterRange(NS::Range::Make(0, frame.passes.size() * 2));
        if (data)
        {
            const auto* stamps = static_cast<const MTL::CounterResultTimestamp*>(data->mutableBytes());
            m_pass_timings.clear();
            for (size_t i = 0; i < frame.passes.size(); ++i)
            {
                const uint64_t begin = stamps[i * 2].timestamp;
                const uint64_t end   = stamps[i * 2 + 1].timestamp;
                if (begin != MTL::CounterErrorValue && end != MTL::CounterErrorValue && end >= begin)
                {
                    m_pass_timings.push_back({frame.passes[i].name,
                                              static_cast<float>(static_cast<double>(end - begin) * ns_per_tick * 1e-6),
                                              frame.passes[i].event});
                }
            }
        }
    }
    if (frame.samples)
    {
        m_free_samples.push_back(frame.samples);
    }
    m_frame_milliseconds = gpu_milliseconds(*frame.buffer);
    if (!frame.isolated.empty())
    {
        for (const GRIPassTiming& timing : frame.isolated)
        {
            m_frame_milliseconds += timing.milliseconds;
        }
        m_pass_timings = std::move(frame.isolated);
    }
    frame.buffer->release();
}

void MetalCommandContext::open_compute_encoder()
{
    MTL_AUTORELEASE_POOL;
    MTL::ComputePassDescriptor* desc  = MTL::ComputePassDescriptor::computePassDescriptor();
    const int32_t               first = time_encoder();
    if (first >= 0)
    {
        MTL::ComputePassSampleBufferAttachmentDescriptor* sample = desc->sampleBufferAttachments()->object(0);
        sample->setSampleBuffer(m_frame.samples);
        sample->setStartOfEncoderSampleIndex(static_cast<NS::UInteger>(first));
        sample->setEndOfEncoderSampleIndex(static_cast<NS::UInteger>(first + 1));
    }
    MTL::ComputeCommandEncoder* raw = m_command_buffer->get_buffer()->computeCommandEncoder(desc);
    IG_CORE_ASSERT(raw, "failed to create compute command encoder");
    m_compute_encoder = new MetalComputeCommandEncoder(raw);
}

void MetalCommandContext::begin_frame()
{
    IG_CORE_ASSERT(!m_command_buffer, "begin_frame called while a frame is already active (end_frame never called)");

    // Compute and render passes share one buffer, so they run in the order they are encoded.
    m_command_buffer = new MetalCommandBuffer(m_device.graphics_queue().get_queue()->commandBuffer());

    wait_for_frames(UINT32_MAX); // only collects what has already finished
    m_isolate     = m_isolate_next;
    m_group_depth = 0;
    m_event.clear();
    m_frame         = {};
    m_frame.samples = m_isolate ? nullptr : acquire_samples();
}

void MetalCommandContext::end_frame()
{
    IG_CORE_ASSERT(m_command_buffer, "end_frame called before begin_frame");
    IG_CORE_ASSERT(!m_render_encoder, "end_frame called with an open render pass — call end_render_pass first");
    IG_CORE_ASSERT(
        !m_compute_encoder,
        "end_frame called with an open compute pass — dispatch must be followed by a transition or memory_barrier");

    if (m_active_viewport)
    {
        m_command_buffer->get_buffer()->presentDrawable(
            reinterpret_cast<const MTL::Drawable*>(m_active_viewport->get_drawable()));
        m_active_viewport->release_drawable();
        m_active_viewport = nullptr;
    }

    m_frame.buffer = m_command_buffer->get_buffer();
    m_frame.buffer->retain();
    m_in_flight.push_back(std::move(m_frame));
    m_frame = {};
    m_command_buffer->get_buffer()->commit();
    delete m_command_buffer;
    m_command_buffer = nullptr;
}

void MetalCommandContext::wait_for_frames(uint32_t max_pending)
{
    size_t done = 0;
    for (; done < m_in_flight.size(); ++done)
    {
        MTL::CommandBuffer* buffer = m_in_flight[done].buffer;
        if (m_in_flight.size() - done > max_pending)
        {
            buffer->waitUntilCompleted();
        }
        else if (buffer->status() < MTL::CommandBufferStatusCompleted)
        {
            break;
        }
        retire(m_in_flight[done]);
    }
    m_in_flight.erase(m_in_flight.begin(), m_in_flight.begin() + static_cast<std::ptrdiff_t>(done));
}

void MetalCommandContext::submit_isolated_pass()
{
    MTL_AUTORELEASE_POOL;
    end_render_encoder();
    end_compute_encoder();
    MTL::CommandBuffer* buffer = m_command_buffer->get_buffer();
    buffer->retain();
    buffer->commit();
    buffer->waitUntilCompleted();
    m_frame.isolated.push_back({m_group, gpu_milliseconds(*buffer), m_event});
    buffer->release();
    delete m_command_buffer;
    m_command_buffer = new MetalCommandBuffer(m_device.graphics_queue().get_queue()->commandBuffer());
}

void MetalCommandContext::push_debug_group(const char* name)
{
    MTL_AUTORELEASE_POOL;
    // Isolated passes have a buffer each, which names them without Metal's own groups.
    if (m_isolate)
    {
        if (m_group_depth++ == 0)
        {
            m_group = name;
        }
        return;
    }
    const String      path  = m_event.empty() ? String(name) : m_event + "/" + name;
    const NS::String* label = NS::String::string(path.c_str(), NS::UTF8StringEncoding);
    if (m_compute_encoder || m_render_encoder)
    {
        // Passes that share an encoder share one timing.
        if (m_frame.samples && !m_frame.passes.empty())
        {
            String& timed = m_frame.passes.back().name;
            timed += timed.empty() ? name : String(" + ") + name;
        }
        if (m_compute_encoder)
        {
            m_compute_encoder->get()->pushDebugGroup(label);
        }
        else
        {
            m_render_encoder->get()->pushDebugGroup(label);
        }
        return;
    }
    IG_CORE_ASSERT(m_command_buffer, "push_debug_group called before begin_frame");
    m_group = name;
    m_command_buffer->get_buffer()->pushDebugGroup(label);
}

void MetalCommandContext::pop_debug_group()
{
    if (m_isolate)
    {
        if (--m_group_depth == 0)
        {
            submit_isolated_pass();
        }
        return;
    }
    if (m_compute_encoder)
    {
        m_compute_encoder->get()->popDebugGroup();
        return;
    }
    if (m_render_encoder)
    {
        m_render_encoder->get()->popDebugGroup();
        return;
    }
    m_group.clear();
    m_command_buffer->get_buffer()->popDebugGroup();
}

void MetalCommandContext::set_pass_event(const char* path)
{
    m_event = path;
}

void MetalCommandContext::begin_render_pass(const GRIRenderPassInfo& info, const Vector<GRIBuffer*>& storage_buffers,
                                            const Vector<GRITexture2D*>& storage_textures)
{
    IG_CORE_ASSERT(!m_render_encoder, "begin_render_pass called with a render pass already open");
    IG_CORE_ASSERT(m_command_buffer, "begin_render_pass called before begin_frame");
    end_compute_encoder();

    GRIRenderPassInfo merged         = m_state_cache.get_pending_pass_info();
    const int32_t     pending_count  = merged.get_num_colour_targets();
    const int32_t     explicit_count = static_cast<int32_t>(info.num_explicit_colour_targets);
    const int32_t     num_slots      = pending_count > explicit_count ? pending_count : explicit_count;

    for (int32_t i = 0; i < num_slots; i++)
    {
        if (i < explicit_count)
        {
            merged.colour_targets[i].render_target = info.colour_targets[i].render_target;
            merged.colour_targets[i].load_action   = info.colour_targets[i].load_action;
            merged.colour_targets[i].store_action  = info.colour_targets[i].store_action;
            merged.colour_targets[i].clear_value   = info.colour_targets[i].clear_value;
        }
        else
        {
            merged.colour_targets[i].render_target = nullptr;
        }
    }

    merged.num_explicit_colour_targets = num_slots;

    if (info.depth_stencil_target.depth_stencil_target)
    {
        merged.depth_stencil_target.depth_stencil_target = info.depth_stencil_target.depth_stencil_target;
    }
    else if (explicit_count > 0)
    {
        merged.depth_stencil_target.depth_stencil_target = nullptr;
    }
    if (merged.depth_stencil_target.depth_stencil_target)
    {
        merged.depth_stencil_target.load_action  = info.depth_stencil_target.load_action;
        merged.depth_stencil_target.store_action = info.depth_stencil_target.store_action;
        merged.depth_stencil_target.clear_depth  = info.depth_stencil_target.clear_depth;
    }

    m_state_cache.set_render_pass_info(merged);

    MTL::RenderPassDescriptor*                       descriptor = m_state_cache.get_render_pass_descriptor();
    MTL::RenderPassSampleBufferAttachmentDescriptor* sample     = descriptor->sampleBufferAttachments()->object(0);
    const int32_t                                    first      = time_encoder();
    sample->setSampleBuffer(first >= 0 ? m_frame.samples : nullptr);
    if (first >= 0)
    {
        sample->setStartOfVertexSampleIndex(static_cast<NS::UInteger>(first));
        sample->setEndOfFragmentSampleIndex(static_cast<NS::UInteger>(first + 1));
        sample->setEndOfVertexSampleIndex(MTL::CounterDontSample);
        sample->setStartOfFragmentSampleIndex(MTL::CounterDontSample);
    }
    m_render_encoder = new MetalRenderCommandEncoder(m_command_buffer->get_buffer()->renderCommandEncoder(descriptor));

    m_bindless_array.encode(m_render_encoder->get());

    for (GRIBuffer* buf : storage_buffers)
    {
        if (!buf)
        {
            continue;
        }
        MetalBuffer* mb = static_cast<MetalBuffer*>(buf);
        m_render_encoder->get()->useResource(mb->get_buffer(), MTL::ResourceUsageRead | MTL::ResourceUsageWrite);
    }
    for (GRITexture2D* tex : storage_textures)
    {
        if (!tex)
        {
            continue;
        }
        MetalTexture2D* mt = static_cast<MetalTexture2D*>(tex);
        m_render_encoder->get()->useResource(mt->get_texture(), MTL::ResourceUsageRead | MTL::ResourceUsageWrite);
    }
}

void MetalCommandContext::end_render_pass()
{
    IG_CORE_ASSERT(m_render_encoder, "end_render_pass called with no open render pass");
    end_render_encoder();
}

void MetalCommandContext::begin_compute_pass(const Vector<GRIBuffer*>&    storage_bufs,
                                             const Vector<GRITexture2D*>& storage_textures)
{
    IG_CORE_ASSERT(m_command_buffer, "begin_compute_pass: no active command buffer");
    IG_CORE_ASSERT(!m_compute_encoder, "begin_compute_pass: compute encoder already open");

    end_render_encoder();

    open_compute_encoder();

    for (GRIBuffer* buf : storage_bufs)
    {
        if (!buf)
        {
            continue;
        }
        auto* mb = static_cast<MetalBuffer*>(buf);
        m_compute_encoder->get()->useResource(mb->get_buffer(), MTL::ResourceUsageRead | MTL::ResourceUsageWrite);
    }
    for (GRITexture2D* tex : storage_textures)
    {
        if (!tex)
        {
            continue;
        }
        auto* mt = static_cast<MetalTexture2D*>(tex);
        m_compute_encoder->get()->useResource(mt->get_texture(), MTL::ResourceUsageRead | MTL::ResourceUsageWrite);
    }
}

void MetalCommandContext::end_compute_pass()
{
    end_compute_encoder();
}

void MetalCommandContext::set_render_targets(uint32_t num_render_targets, const GRIRenderTargetView* render_targets,
                                             const GRIDepthRenderTargetView* depth_stencil_target)
{
    IG_CORE_ASSERT(num_render_targets <= max_simultaneous_render_targets, "");
    MTL_AUTORELEASE_POOL;

    GRIDepthRenderTargetView depth_target =
        depth_stencil_target ? *depth_stencil_target : GRIDepthRenderTargetView(nullptr);

    GRIRenderTargetsInfo info(num_render_targets, render_targets, depth_target);
    set_render_targets_and_clear(info);
}

void MetalCommandContext::set_render_targets_and_clear(const GRIRenderTargetsInfo& info)
{
    GRIRenderPassInfo pending{};
    for (uint32_t i = 0; i < info.num_targets; i++)
    {
        pending.colour_targets[i].render_target     = info.colour_targets[i].texture;
        pending.colour_targets[i].mip_index         = info.colour_targets[i].mip_index;
        pending.colour_targets[i].array_slice_index = info.colour_targets[i].array_slice_index;
    }

    pending.num_explicit_colour_targets               = info.num_targets;
    pending.depth_stencil_target.depth_stencil_target = info.depth_stencil_target.texture;
    m_state_cache.set_pending_pass_info(pending);
}

void MetalCommandContext::set_vertex_buffer(GRIBuffer* buffer, uint32_t offset, uint32_t buffer_index)
{
    IG_CORE_ASSERT(m_render_encoder, "set_vertex_buffer called with no active render pass");
    IG_CORE_ASSERT(buffer, "set_vertex_buffer called with null buffer");
    MetalBuffer* metal_buffer = resource_cast<GRIBuffer>(buffer);
    m_render_encoder->get()->setVertexBuffer(metal_buffer->get_buffer(), offset, buffer_index);
}

void MetalCommandContext::set_index_buffer(GRIBuffer* buffer, GRIIndexFormat format, uint32_t offset)
{
    m_state_cache.set_index_buffer(resource_cast<GRIBuffer>(buffer)->get_buffer(),
                                   (format == GRIIndexFormat::Uint16) ? MTL::IndexTypeUInt16 : MTL::IndexTypeUInt32,
                                   offset);
}

void MetalCommandContext::draw_indexed_primitives(uint32_t index_count, uint32_t first_index, int32_t vertex_offset)
{
    check_bindings();
    IG_CORE_ASSERT(m_render_encoder, "draw_indexed_primitives called with no active render pass");
    IG_CORE_ASSERT(m_state_cache.get_index_buffer(), "draw_indexed_primitives called with no index buffer bound");

    const uint32_t index_stride =
        (m_state_cache.get_index_type() == MTL::IndexTypeUInt16) ? sizeof(uint16_t) : sizeof(uint32_t);
    const NS::UInteger byte_offset = m_state_cache.get_index_buffer_offset() + first_index * index_stride;

    m_render_encoder->get()->drawIndexedPrimitives(m_state_cache.get_primitive_type(), index_count,
                                                   m_state_cache.get_index_type(), m_state_cache.get_index_buffer(),
                                                   byte_offset, 1, vertex_offset, 0);
}

// Buffers are indexed by set, textures and samplers by binding.
void MetalCommandContext::set_uniform_buffer(GRIBuffer* buffer, GRIBinding slot, GRIShaderStage stage, uint32_t offset)
{
    m_bindings.bind(slot, GRIBindingKind::Buffer, stage);
    MetalBuffer* metal_buffer = resource_cast<GRIBuffer>(buffer);
    if (stage == GRIShaderStage::Vertex)
    {
        IG_CORE_ASSERT(m_render_encoder, "set_uniform_buffer(Vertex): no active render encoder");
        m_render_encoder->get()->setVertexBuffer(metal_buffer->get_buffer(), offset, slot.set);
    }
    else if (stage == GRIShaderStage::Pixel)
    {
        IG_CORE_ASSERT(m_render_encoder, "set_uniform_buffer(Pixel): no active render encoder");
        m_render_encoder->get()->setFragmentBuffer(metal_buffer->get_buffer(), offset, slot.set);
    }
    else if (stage == GRIShaderStage::Compute)
    {
        IG_CORE_ASSERT(m_compute_encoder, "set_uniform_buffer(Compute): no active compute encoder");
        m_compute_encoder->get()->setBuffer(metal_buffer->get_buffer(), offset, slot.set);
    }
}

// Metal has this many sampler slots, and textures go well past them.
constexpr uint32_t k_sampler_slots = 16;

void MetalCommandContext::set_texture(GRITexture2D* texture, GRIBinding binding, GRIShaderStage stage)
{
    m_bindings.bind(binding, GRIBindingKind::Texture, stage);
    const uint32_t  slot      = binding.binding;
    MetalTexture2D* metal_tex = resource_cast<GRITexture2D>(texture);
    if (stage == GRIShaderStage::Pixel)
    {
        IG_CORE_ASSERT(m_render_encoder, "set_texture(Pixel): no active render pass");
        m_render_encoder->get()->setFragmentTexture(metal_tex->get_texture(), slot);
        if (slot < k_sampler_slots)
        {
            m_render_encoder->get()->setFragmentSamplerState(m_default_sampler, slot);
        }
    }
    else if (stage == GRIShaderStage::Vertex)
    {
        IG_CORE_ASSERT(m_render_encoder, "set_texture(Vertex): no active render pass");
        m_render_encoder->get()->setVertexTexture(metal_tex->get_texture(), slot);
        if (slot < k_sampler_slots)
        {
            m_render_encoder->get()->setVertexSamplerState(m_default_sampler, slot);
        }
    }
    else if (stage == GRIShaderStage::Compute)
    {
        IG_CORE_ASSERT(m_compute_encoder, "set_texture(Compute): no active compute pass");
        m_compute_encoder->get()->setTexture(metal_tex->get_texture(), slot);
        if (slot < k_sampler_slots)
        {
            m_compute_encoder->get()->setSamplerState(m_default_sampler, slot);
        }
    }
}

void MetalCommandContext::set_graphics_pipeline_state(GRIPipelineState* pipeline_state)
{
    IG_CORE_ASSERT(m_render_encoder, "set_graphics_pipeline_state called with no active render encoder");
    MetalPipelineState* pso = resource_cast<GRIPipelineState>(pipeline_state);
    m_bindings.reset(&pipeline_state->required_bindings);
    m_render_encoder->get()->setRenderPipelineState(pso->get_pipeline_state());
    if (pso->get_depth_stencil_state())
    {
        m_render_encoder->get()->setDepthStencilState(pso->get_depth_stencil_state());
    }
    m_render_encoder->get()->setCullMode(pso->get_cull_mode());
    m_render_encoder->get()->setTriangleFillMode(pso->get_fill_mode());
    m_render_encoder->get()->setFrontFacingWinding(pso->get_winding());
    m_state_cache.set_primitive_type(pso->get_primitive_type());
}

void MetalCommandContext::set_viewport(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    IG_CORE_ASSERT(m_render_encoder, "set_viewport called with no active render encoder");
    m_render_encoder->get()->setViewport({static_cast<double>(x), static_cast<double>(y), static_cast<double>(width),
                                          static_cast<double>(height), 0.0, 1.0});
    m_render_encoder->get()->setScissorRect({x, y, width, height});
}

void MetalCommandContext::set_front_face(bool ccw)
{
    IG_CORE_ASSERT(m_render_encoder, "set_front_face called with no active render encoder");
    m_render_encoder->get()->setFrontFacingWinding(ccw ? MTL::WindingCounterClockwise : MTL::WindingClockwise);
}

void MetalCommandContext::set_depth_bias(float constant, float slope, bool clamp_depth)
{
    IG_CORE_ASSERT(m_render_encoder, "set_depth_bias called with no active render encoder");
    m_render_encoder->get()->setDepthBias(constant, slope, 0.0f);
    m_render_encoder->get()->setDepthClipMode(clamp_depth ? MTL::DepthClipModeClamp : MTL::DepthClipModeClip);
}

void MetalCommandContext::draw_primitives(uint32_t vertex_count, uint32_t first_vertex)
{
    check_bindings();
    IG_CORE_ASSERT(m_render_encoder, "draw_primitives called with no active render encoder");
    m_render_encoder->get()->drawPrimitives(m_state_cache.get_primitive_type(), first_vertex, vertex_count);
}

void MetalCommandContext::draw_indexed_primitives_instanced(uint32_t index_count, uint32_t instance_count,
                                                            uint32_t base_instance, uint32_t first_index,
                                                            int32_t vertex_offset)
{
    check_bindings();
    IG_CORE_ASSERT(m_render_encoder, "draw_indexed_primitives_instanced called with no active render pass");
    IG_CORE_ASSERT(m_state_cache.get_index_buffer(),
                   "draw_indexed_primitives_instanced called with no index buffer bound");

    const uint32_t index_stride =
        (m_state_cache.get_index_type() == MTL::IndexTypeUInt16) ? sizeof(uint16_t) : sizeof(uint32_t);
    const NS::UInteger byte_offset = m_state_cache.get_index_buffer_offset() + first_index * index_stride;

    m_render_encoder->get()->drawIndexedPrimitives(m_state_cache.get_primitive_type(), index_count,
                                                   m_state_cache.get_index_type(), m_state_cache.get_index_buffer(),
                                                   byte_offset, instance_count, vertex_offset, base_instance);
}

void MetalCommandContext::set_compute_pipeline_state(GRIComputePipelineState* pso)
{
    IG_CORE_ASSERT(m_command_buffer, "set_compute_pipeline_state called before begin_frame");
    IG_CORE_ASSERT(pso, "set_compute_pipeline_state: null PSO");

    end_render_encoder();

    if (!m_compute_encoder)
    {
        open_compute_encoder();
    }

    m_bindings.reset(&pso->required_bindings);
    auto* mpso                = static_cast<MetalComputePipelineState*>(pso);
    m_active_threadgroup_size = mpso->get_threadgroup_size();
    m_compute_encoder->get()->setComputePipelineState(mpso->get_pso());
}

void MetalCommandContext::set_storage_buffer(GRIBuffer* buffer, GRIBinding slot, GRIShaderStage stage, uint32_t offset)
{
    set_uniform_buffer(buffer, slot, stage, offset);
}

void MetalCommandContext::set_storage_texture(GRITexture2D* texture, GRIBinding slot, uint32_t mip_level,
                                              uint32_t array_slice)
{
    m_bindings.bind(slot, GRIBindingKind::Texture, GRIShaderStage::Compute);
    IG_CORE_ASSERT(m_compute_encoder, "set_storage_texture: no active compute encoder");
    resource_cast<GRITexture2D>(texture)->bind_storage(m_compute_encoder->get(), slot.binding, mip_level, array_slice);
}

void MetalCommandContext::set_compute_sampler(GRISamplerState* sampler, GRIBinding slot)
{
    IG_CORE_ASSERT(m_compute_encoder, "set_compute_sampler: no active compute encoder");
    IG_CORE_ASSERT(sampler, "set_compute_sampler: null sampler");
    m_compute_encoder->get()->setSamplerState(resource_cast<GRISamplerState>(sampler)->get_sampler(), slot.binding);
}

void MetalCommandContext::check_bindings() const
{
    [[maybe_unused]] const GRIRequiredBinding* unbound = m_bindings.missing();
    IG_CORE_ASSERT(!unbound, "a draw or dispatch reads a resource nothing bound: " + unbound->name);
}

void MetalCommandContext::dispatch(uint32_t x, uint32_t y, uint32_t z)
{
    check_bindings();
    IG_CORE_ASSERT(m_compute_encoder, "dispatch: no active compute encoder");
    m_compute_encoder->get()->dispatchThreadgroups(MTL::Size{x, y, z}, m_active_threadgroup_size);
}

void MetalCommandContext::dispatch_indirect(GRIBuffer* args_buf, uint32_t byte_offset)
{
    check_bindings();
    IG_CORE_ASSERT(m_compute_encoder, "dispatch_indirect: no active compute encoder");
    m_compute_encoder->get()->dispatchThreadgroups(static_cast<MetalBuffer*>(args_buf)->get_buffer(), byte_offset,
                                                   m_active_threadgroup_size);
}

void MetalCommandContext::draw_indexed_primitives_indirect(GRIBuffer* args_buf, uint32_t byte_offset)
{
    check_bindings();
    IG_CORE_ASSERT(m_render_encoder, "draw_indexed_primitives_indirect: no active render encoder");
    IG_CORE_ASSERT(m_state_cache.get_index_buffer(), "draw_indexed_primitives_indirect: no index buffer bound");
    auto* mb = static_cast<MetalBuffer*>(args_buf);
    m_render_encoder->get()->drawIndexedPrimitives(
        m_state_cache.get_primitive_type(), m_state_cache.get_index_type(), m_state_cache.get_index_buffer(),
        m_state_cache.get_index_buffer_offset(), mb->get_buffer(), byte_offset);
}

void MetalCommandContext::init_bindless_array(MTL::Function* ps_function)
{
    m_bindless_array.init(m_device.get_device(), ps_function);
}

void MetalCommandContext::unregister_bindless_texture(uint32_t index)
{
    m_bindless_array.unregister_texture(index);
}

uint32_t MetalCommandContext::register_bindless_texture(GRITexture2DPtr texture)
{
    return m_bindless_array.register_texture(std::move(texture));
}

void MetalCommandContext::memory_barrier(GRIResource* resource, GRIAccessFlags old_access, GRIAccessFlags new_access)
{
    const bool old_cw = has_flag(old_access, GRIAccessFlags::ComputeWrite);
    const bool new_compute =
        has_flag(new_access, GRIAccessFlags::ComputeWrite) || has_flag(new_access, GRIAccessFlags::ComputeRead);

    if (old_cw && new_compute && m_compute_encoder)
    {
        m_compute_encoder->get()->memoryBarrier(MTL::BarrierScopeBuffers | MTL::BarrierScopeTextures);
        return;
    }

    end_compute_encoder();
    end_render_encoder();
}

} // namespace Ignis
