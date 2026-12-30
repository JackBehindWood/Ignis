#pragma once

#include "Ignis/Foundation/String.h"
#include "Ignis/Rendering/GRI/GRICommandList.h"
#include "Ignis/Rendering/Core/PipelineEntry.h"

namespace Ignis
{
// Binds a pipeline's resources under the names its shaders declare, to every stage that uses them.
// A name the pipeline does not declare binds nothing and returns false.
class ShaderBinder
{
public:
    // Both set the pipeline, so nothing can be bound ahead of it.
    ShaderBinder(GRICommandList& cmd, const PipelineEntry& pipeline);
    ShaderBinder(GRICommandList& cmd, const ComputePipelineEntry& pipeline);

    bool texture(StringView name, GRITexture2D* texture);
    bool uniform_buffer(StringView name, GRIBuffer* buffer, uint32_t offset = 0);
    bool storage_buffer(StringView name, GRIBuffer* buffer, uint32_t offset = 0);
    bool storage_texture(StringView name, GRITexture2D* texture, uint32_t mip = 0, uint32_t slice = 0);
    bool sampler(StringView name, GRISamplerState* sampler);

private:
    const MergedResourceBinding* find(StringView name, MergedResourceType type) const;

    GRICommandList*                 m_cmd;
    const MergedPipelineReflection* m_layout;
};
// Uploads a pass's own constants for this frame.
void bind_uniform(ShaderBinder& binder, const char* name, const void* data, uint32_t size);

} // namespace Ignis
