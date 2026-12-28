#include "igpch.h"
#include "RGResources.h"

namespace Ignis
{
namespace
{

bool contains(const Vector<uint16_t>& ids, uint16_t id)
{
    return std::find(ids.begin(), ids.end(), id) != ids.end();
}

bool declares_texture(const RGPassBase& pass, uint16_t id)
{
    for (uint32_t slot = 0; slot < pass.num_color_slots; ++slot)
    {
        if (pass.color_slots[slot].texture_id == id)
        {
            return true;
        }
    }
    return (pass.has_depth && pass.depth_slot.texture_id == id) || contains(pass.texture_reads, id) ||
           contains(pass.texture_writes, id) || contains(pass.storage_texture_reads, id) ||
           contains(pass.storage_texture_writes, id);
}

} // namespace

GRITexture2D* RGResources::get(RGTextureHandle handle) const
{
    GRITexture2D* texture = try_get(handle);
    IG_CORE_ASSERT(texture, "RGResources: the pass did not declare this texture");
    return texture;
}

GRITexture2D* RGResources::try_get(RGTextureHandle handle) const
{
    return handle.is_valid() && declares_texture(m_pass, handle.id) ? m_textures[handle.id] : nullptr;
}

GRIBuffer* RGResources::get(RGBufferHandle handle) const
{
    const bool declared =
        handle.is_valid() &&
        (contains(m_pass.buffer_reads, handle.id) || contains(m_pass.buffer_writes, handle.id) ||
         contains(m_pass.storage_buffer_reads, handle.id) || contains(m_pass.storage_buffer_writes, handle.id));
    IG_CORE_ASSERT(declared, "RGResources: the pass did not declare this buffer");
    return declared ? m_buffers[handle.id] : nullptr;
}

} // namespace Ignis
