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
    if (w == 0 || h == 0 ||
        (w == m_state.width && h == m_state.height && m_state.samples == Renderer::get_scene_samples()))
    {
        return;
    }

    m_state.velocity_rt      = nullptr;
    m_state.overlay_depth_rt = nullptr;
    m_state.reactive_rt      = nullptr;
    m_state.screen_normal_rt = nullptr;
    m_state.screen_depth_rt  = nullptr;
    m_state.history_stale    = true;

    m_state.width  = w;
    m_state.height = h;

    m_state.samples = Renderer::get_scene_samples();

    GRITexture2DDesc color_desc;
    color_desc.sample_count   = m_state.samples;
    color_desc.width          = w;
    color_desc.height         = h;
    color_desc.num_mip_levels = 1;
    color_desc.format         = GRIPixelFormat::RGBA16Float;
    m_state.color_rt          = RenderSystem::get_gri()->create_texture2d(color_desc);

    GRITexture2DDesc ldr_desc;
    ldr_desc.width          = w;
    ldr_desc.height         = h;
    ldr_desc.num_mip_levels = 1;
    ldr_desc.format         = GRIPixelFormat::BGRA8Unorm;
    m_state.ldr_rt          = RenderSystem::get_gri()->create_texture2d(ldr_desc);

    GRITexture2DDesc depth_desc;
    depth_desc.width          = w;
    depth_desc.height         = h;
    depth_desc.num_mip_levels = 1;
    depth_desc.format         = GRIPixelFormat::Depth32Float;
    m_state.resolved_depth_rt = m_state.samples > 1 ? RenderSystem::get_gri()->create_texture2d(depth_desc) : nullptr;
    depth_desc.sample_count   = m_state.samples;
    m_state.depth_rt          = RenderSystem::get_gri()->create_texture2d(depth_desc);
}

uint32_t SceneView::post_debug_mode() const
{
    if (debug_mode == k_luminance_debug_mode)
    {
        return 2;
    }
    const DebugView* view = Renderer::get_modules().debug_view(debug_mode);
    return view ? view->develop_view : 0;
}

uint32_t SceneView::scene_debug_mode() const
{
    if (debug_mode < k_first_pass_debug_mode || debug_mode == k_shadow_debug_mode)
    {
        return debug_mode;
    }
    const DebugView* view = Renderer::get_modules().debug_view(debug_mode);
    return view && view->in_scene ? debug_mode : 0;
}

void SceneView::bind_frame(ShaderBinder& binder) const
{
    binder.uniform_buffer("g_frame", m_state.overlay_frame.buffer, m_state.overlay_frame.offset);
}

} // namespace Ignis
