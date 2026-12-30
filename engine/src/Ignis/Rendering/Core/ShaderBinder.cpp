#include "igpch.h"
#include "ShaderBinder.h"
#include "Ignis/Rendering/Core/Renderer.h"

namespace Ignis
{
namespace
{

template <typename Bind>
void each_stage(const MergedResourceBinding& resource, Bind&& bind)
{
    if (resource.stage_mask & kStageBit_Vertex)
    {
        bind(GRIShaderStage::Vertex);
    }
    if (resource.stage_mask & kStageBit_Pixel)
    {
        bind(GRIShaderStage::Pixel);
    }
    if (resource.stage_mask & kStageBit_Compute)
    {
        bind(GRIShaderStage::Compute);
    }
}

GRIBinding slot_of(const MergedResourceBinding& resource)
{
    return {resource.set, resource.binding};
}

} // namespace

ShaderBinder::ShaderBinder(GRICommandList& cmd, const PipelineEntry& pipeline)
    : m_cmd(&cmd),
      m_layout(&pipeline.layout)
{
    cmd.set_graphics_pipeline_state(pipeline.pso.get());
}

ShaderBinder::ShaderBinder(GRICommandList& cmd, const ComputePipelineEntry& pipeline)
    : m_cmd(&cmd),
      m_layout(&pipeline.layout)
{
    cmd.set_compute_pipeline_state(pipeline.pso.get());
}

const MergedResourceBinding* ShaderBinder::find(StringView name, MergedResourceType type) const
{
    const MergedResourceBinding* resource = m_layout->find(name);
    return resource && resource->type == type ? resource : nullptr;
}

bool ShaderBinder::texture(StringView name, GRITexture2D* texture)
{
    const MergedResourceBinding* resource = find(name, MergedResourceType::SeparateImage);
    if (!resource)
    {
        return false;
    }
    each_stage(*resource, [&](GRIShaderStage stage) { m_cmd->set_texture(texture, slot_of(*resource), stage); });
    return true;
}

bool ShaderBinder::uniform_buffer(StringView name, GRIBuffer* buffer, uint32_t offset)
{
    const MergedResourceBinding* resource = find(name, MergedResourceType::UniformBuffer);
    if (!resource)
    {
        return false;
    }
    each_stage(*resource,
               [&](GRIShaderStage stage) { m_cmd->set_uniform_buffer(buffer, slot_of(*resource), stage, offset); });
    return true;
}

bool ShaderBinder::storage_buffer(StringView name, GRIBuffer* buffer, uint32_t offset)
{
    const MergedResourceBinding* resource = find(name, MergedResourceType::StorageBuffer);
    if (!resource)
    {
        return false;
    }
    each_stage(*resource,
               [&](GRIShaderStage stage) { m_cmd->set_storage_buffer(buffer, slot_of(*resource), stage, offset); });
    return true;
}

// Also takes a sampled image, for passes that read a texture without a sampler view of one mip.
bool ShaderBinder::storage_texture(StringView name, GRITexture2D* texture, uint32_t mip, uint32_t slice)
{
    const MergedResourceBinding* resource = m_layout->find(name);
    if (!resource ||
        (resource->type != MergedResourceType::StorageTexture && resource->type != MergedResourceType::SeparateImage))
    {
        return false;
    }
    m_cmd->set_storage_texture(texture, slot_of(*resource), mip, slice);
    return true;
}

bool ShaderBinder::sampler(StringView name, GRISamplerState* sampler)
{
    const MergedResourceBinding* resource = find(name, MergedResourceType::SeparateSampler);
    if (!resource)
    {
        return false;
    }
    m_cmd->set_compute_sampler(sampler, slot_of(*resource));
    return true;
}

void bind_uniform(ShaderBinder& binder, const char* name, const void* data, uint32_t size)
{
    const auto uniforms = Renderer::get_frame_allocator().allocate(data, size);
    binder.uniform_buffer(name, uniforms.buffer, uniforms.offset);
}

} // namespace Ignis
