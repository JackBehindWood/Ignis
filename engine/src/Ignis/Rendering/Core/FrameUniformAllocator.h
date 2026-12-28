#pragma once

#include "Ignis/Rendering/GRI/GRIResource.h"

namespace Ignis
{
// Frames the CPU may record ahead of the GPU; whatever it rewrites each frame exists this many times.
inline constexpr uint32_t k_frames_in_flight = 2;

class FrameUniformAllocator
{
public:
    void init(uint32_t total_size_bytes);
    void shutdown();

    void begin_frame();
    void end_frame();

    struct Allocation
    {
        GRIBuffer* buffer;
        uint32_t   offset;
    };

    Allocation allocate(const void* data, uint32_t size);

    // Which of the k_frames_in_flight copies the current frame owns.
    uint32_t get_frame_index() const
    {
        return m_frame_index;
    }

private:
    static constexpr uint32_t k_alignment = 256;

    GRIBufferPtr m_ring_buffer;
    uint8_t*     m_mapped_ptr  = nullptr;
    uint32_t     m_region_size = 0;
    uint32_t     m_head        = 0;
    uint32_t     m_frame_index = 0;
};
} // namespace Ignis
