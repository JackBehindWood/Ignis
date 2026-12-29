#include "igpch.h"
#include "RenderTexture2D.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/GRI/GRI.h"

namespace Ignis
{

RenderTexture2D::~RenderTexture2D()
{
    if (m_bindless_index != k_unregistered && RenderSystem::get_gri())
    {
        RenderSystem::get_gri()->unregister_bindless_texture(m_bindless_index);
        ++s_bindless_revision;
    }
}

uint32_t RenderTexture2D::get_bindless_index()
{
    if (m_bindless_index == k_unregistered)
    {
        m_bindless_index = RenderSystem::get_gri()->register_bindless_texture(m_texture);
        ++s_bindless_revision;
    }
    return m_bindless_index;
}

} // namespace Ignis
