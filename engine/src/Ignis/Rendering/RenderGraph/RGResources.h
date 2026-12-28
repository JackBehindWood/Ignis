#pragma once

#include "RGPass.h"
#include <Ignis/Foundation/Vector.h>
#include <Ignis/Rendering/GRI/GRIResource.h>

namespace Ignis
{

// What a pass may touch: the physical resources behind the handles it declared. Valid only inside the pass.
class RGResources
{
public:
    RGResources(const RGPassBase& pass, const Vector<GRITexture2D*>& textures, const Vector<GRIBuffer*>& buffers)
        : m_pass(pass),
          m_textures(textures),
          m_buffers(buffers)
    {
    }

    GRITexture2D* get(RGTextureHandle handle) const;
    GRIBuffer*    get(RGBufferHandle handle) const;
    // nullptr when the pass did not declare it.
    GRITexture2D* try_get(RGTextureHandle handle) const;

private:
    const RGPassBase&            m_pass;
    const Vector<GRITexture2D*>& m_textures;
    const Vector<GRIBuffer*>&    m_buffers;
};

} // namespace Ignis
