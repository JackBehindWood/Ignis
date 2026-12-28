#include "igpch.h"
#include "SceneView.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/RenderSystem.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/GRI/GRI.h"

namespace Ignis
{

void SceneView::resize(uint32_t w, uint32_t h)
{
    if (w == 0 || h == 0 || (w == m_rt_width && h == m_rt_height))
    {
        return;
    }

    m_rt_width  = w;
    m_rt_height = h;

    m_samples = Renderer::get_config().msaa_samples;

    GRITexture2DDesc color_desc;
    color_desc.sample_count   = m_samples;
    color_desc.width          = w;
    color_desc.height         = h;
    color_desc.num_mip_levels = 1;
    color_desc.format         = GRIPixelFormat::RGBA16Float;
    m_color_rt                = RenderSystem::get_gri()->create_texture2d(color_desc);

    GRITexture2DDesc ldr_desc;
    ldr_desc.width          = w;
    ldr_desc.height         = h;
    ldr_desc.num_mip_levels = 1;
    ldr_desc.format         = GRIPixelFormat::BGRA8Unorm;
    m_ldr_rt                = RenderSystem::get_gri()->create_texture2d(ldr_desc);

    GRITexture2DDesc depth_desc;
    depth_desc.width          = w;
    depth_desc.height         = h;
    depth_desc.num_mip_levels = 1;
    depth_desc.format         = GRIPixelFormat::Depth32Float;
    m_resolved_depth_rt       = m_samples > 1 ? RenderSystem::get_gri()->create_texture2d(depth_desc) : nullptr;
    depth_desc.sample_count   = m_samples;
    m_depth_rt                = RenderSystem::get_gri()->create_texture2d(depth_desc);
}

void SceneView::bind_frame(ShaderBinder& binder) const
{
    binder.uniform_buffer("g_frame", m_frame.buffer, m_frame.offset);
}

} // namespace Ignis
