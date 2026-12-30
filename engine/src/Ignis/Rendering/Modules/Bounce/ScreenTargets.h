#pragma once

#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/GRI/GRI.h"
#include "Ignis/Rendering/GRI/GRIResource.h"

namespace Ignis
{

// A full resolution result a view keeps, made when first asked for.
inline GRITexture2D* screen_target(GRITexture2DPtr& texture, uint32_t width, uint32_t height, GRIPixelFormat format)
{
    if (!texture)
    {
        GRITexture2DDesc desc;
        desc.width                  = width;
        desc.height                 = height;
        desc.format                 = format;
        desc.allow_unordered_access = true;
        texture                     = RenderSystem::get_gri()->create_texture2d(desc);
    }
    return texture.get();
}

} // namespace Ignis
