#pragma once

#include "RGResource.h"
#include <Ignis/Rendering/GRI/GRIResource.h>

namespace Ignis
{

// A resource kept across frames as two copies, so a pass can read the last frame's while writing this one's. Only the
// GPU may write them.
class RGHistory
{
public:
    // For camera cuts: the next import reports nothing to read.
    void invalidate()
    {
        m_valid = false;
    }

protected:
    friend class RGBuilder;

    // Called once the graph has run a pass that wrote the current copy.
    void advance()
    {
        m_current ^= 1;
        m_valid = true;
    }

    uint32_t m_current = 0;
    bool     m_valid   = false;
};

class RGHistoryTexture : public RGHistory
{
public:
    // Of the copies it holds now.
    const RGTextureDesc& desc() const
    {
        return m_desc;
    }

private:
    friend class RGBuilder;

    GRITexture2DPtr m_textures[2];
    RGTextureDesc   m_desc{};
};

class RGHistoryBuffer : public RGHistory
{
    friend class RGBuilder;

    GRIBufferPtr m_buffers[2];
    RGBufferDesc m_desc{};
};

struct RGHistoryTextureHandles
{
    RGTextureHandle current;
    RGTextureHandle previous;
    bool            previous_valid = false;
};

struct RGHistoryBufferHandles
{
    RGBufferHandle current;
    RGBufferHandle previous;
    bool           previous_valid = false;
};

} // namespace Ignis
