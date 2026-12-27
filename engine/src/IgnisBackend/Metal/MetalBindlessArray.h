#pragma once

#include "Ignis/Rendering/GRI/GRIResource.h"

#include <Metal/Metal.hpp>

namespace Ignis
{

class MetalBindlessArray
{
public:
    static constexpr uint32_t k_initial_capacity = 256;

    MetalBindlessArray() = default;
    ~MetalBindlessArray();

    MetalBindlessArray(const MetalBindlessArray&)            = delete;
    MetalBindlessArray& operator=(const MetalBindlessArray&) = delete;

    void     init(MTL::Device* device, MTL::Function* ps_function);
    uint32_t register_texture(GRITexture2DPtr texture);
    // The slot shows slot 0 (default white) until it is handed out again.
    void unregister_texture(uint32_t index);
    void encode(MTL::RenderCommandEncoder* enc);
    void clear();

    bool is_ready() const
    {
        return m_encoder != nullptr;
    }
    uint32_t count() const
    {
        return static_cast<uint32_t>(m_entries.size());
    }

private:
    void grow(uint32_t new_capacity);
    void set_slot(uint32_t index, GRITexture2DPtr texture);
    void rebuild();

    Vector<GRITexture2DPtr> m_entries;
    Vector<uint32_t>        m_free_slots;
    Vector<MTL::Texture*>   m_tex_ptrs; // raw ptrs for batched useResources — kept in sync with m_entries

    MTL::Device*          m_device   = nullptr;
    MTL::ArgumentEncoder* m_encoder  = nullptr;
    MTL::Buffer*          m_arg_buf  = nullptr;
    NS::UInteger          m_stride   = 0;
    uint32_t              m_capacity = 0;
    bool                  m_dirty    = true;
};

} // namespace Ignis
