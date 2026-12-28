#include <Ignis.h>
#include "Assets/Thumbnails/ThumbnailRenderer.h"
#include "Assets/Thumbnails/PreviewSphere.h"
#include <Ignis/Rendering/Core/ShaderBinder.h>
#include <Ignis/Rendering/Lighting/LightBuffers.h>
#include <Ignis/Math/MeshVertex.h>
#include <Ignis/Rendering/Core/RenderSystem.h>
#include <Ignis/Rendering/Core/Renderer.h>
#include <Ignis/Rendering/GRI/GRIDefinitions.h>

namespace Ignis
{

static constexpr uint32_t k_uniform_buf_size = 65536;
// Draws that fit the uniform buffer's region; a longer queue is submitted in several frames.
static constexpr size_t k_batch_size = 4;

static void make_thumbnail_frame_data(Math::Vec3f center, float radius, GPUFrameData& out)
{
    using namespace Math;
    const Vec3f eye  = center + Vec3f{0.55f, 0.40f, 1.10f} * (radius * 2.5f);
    const Vec3f up   = Vec3f{0.0f, 1.0f, 0.0f};
    const Mat4f view = look_at(eye, center, up);
    const Mat4f proj = perspective_reversed(0.7854f, 1.0f, radius * 0.01f, radius * 20.0f);

    out                  = {};
    out.view_projection  = proj * view;
    out.camera_world_pos = eye;
    out.encode_output    = 1;
    // Emissive is authored in nits; this view lights itself with a sun of old, unitless brightness.
    out.pre_exposure = 1.0f / Photometry::k_legacy_scale;

    out.num_directional_lights = 1;
}

static Vector<GPULightData> make_thumbnail_lights()
{
    GPULightData sun;
    sun.type      = LightType::Directional;
    sun.direction = Math::normalized(Math::Vec3f{0.577f, -0.577f, -0.577f});
    sun.intensity = 2.0f;
    return {sun};
}

// The same view as the frame data, for the sky behind the preview.
static SkyCamera make_thumbnail_sky_camera(Math::Vec3f center, float radius)
{
    using namespace Math;
    const Vec3f eye = center + Vec3f{0.55f, 0.40f, 1.10f} * (radius * 2.5f);
    return SkyCamera::from_matrices(look_at(eye, center, Vec3f{0.0f, 1.0f, 0.0f}),
                                    perspective_reversed(0.7854f, 1.0f, radius * 0.01f, radius * 20.0f));
}

GRITexture2DPtr ThumbnailRenderer::create_target()
{
    GRITexture2DDesc desc;
    desc.width  = k_size;
    desc.height = k_size;
    desc.format = GRIPixelFormat::RGBA8Unorm;
    return RenderSystem::get_gri()->create_texture2d(desc);
}

void ThumbnailRenderer::init()
{
    m_uniform_alloc.init(k_uniform_buf_size);
    m_sphere_mesh = make_preview_sphere();

    struct GPUInstanceData
    {
        float    world_matrix[16];
        uint32_t material_index;
        uint32_t _pad[3];
    };
    const GPUInstanceData identity = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, 0, {0, 0, 0}};
    GRIBufferDesc         inst_desc;
    inst_desc.size          = sizeof(GPUInstanceData);
    inst_desc.usage         = GRIBufferUsage::UniformBuffer;
    m_identity_instance_buf = RenderSystem::get_gri()->create_buffer(inst_desc, &identity);

    const uint32_t zero_idx = 0;
    GRIBufferDesc  vis_desc;
    vis_desc.size      = sizeof(uint32_t);
    vis_desc.usage     = GRIBufferUsage::UniformBuffer;
    m_zero_visible_buf = RenderSystem::get_gri()->create_buffer(vis_desc, &zero_idx);
}

void ThumbnailRenderer::shutdown()
{
    m_queue.clear();
    m_sphere_mesh.reset();
    m_depth_buffers.clear();
    m_identity_instance_buf.reset();
    m_zero_visible_buf.reset();
    m_uniform_alloc.shutdown();
}

GRITexture2D* ThumbnailRenderer::depth_buffer(uint32_t width, uint32_t height)
{
    GRITexture2DPtr& depth = m_depth_buffers[(static_cast<uint64_t>(width) << 32) | height];
    if (!depth)
    {
        GRITexture2DDesc desc;
        desc.width  = width;
        desc.height = height;
        desc.format = GRIPixelFormat::Depth32Float;
        depth       = RenderSystem::get_gri()->create_texture2d(desc);
    }
    return depth.get();
}

bool ThumbnailRenderer::has_pending() const
{
    return !m_queue.empty();
}

void ThumbnailRenderer::enqueue(ThumbnailRenderRequest req)
{
    if (req.mesh && req.material && req.output_rt)
    {
        m_queue.push_back(req);
    }
}

void ThumbnailRenderer::flush()
{
    if (m_queue.empty())
    {
        return;
    }

    GRICommandList& cmd = RenderSystem::get_command_list();

    for (size_t index = 0; index < m_queue.size(); ++index)
    {
        const ThumbnailRenderRequest& req = m_queue[index];
        if (index % k_batch_size == 0)
        {
            cmd.begin_frame();
            m_uniform_alloc.begin_frame();
        }
        GPUFrameData fu;
        make_thumbnail_frame_data(req.bounds_center, req.bounds_radius, fu);
        FrameUniformAllocator::Allocation fu_alloc = m_uniform_alloc.allocate(&fu, sizeof(fu));

        GRIBuffer*           vb          = req.mesh->get_vertex_buffer();
        GRIBuffer*           ib          = req.mesh->get_index_buffer();
        const uint32_t       index_count = req.mesh->get_index_count();
        const GRIIndexFormat idx_fmt     = req.mesh->get_index_format();

        IG_ASSERT(req.material->get_pipeline_state(), "ThumbnailRenderer: missing pipeline state for material");
        IG_ASSERT(vb, "ThumbnailRenderer: missing vertex buffer for mesh");
        IG_ASSERT(ib, "ThumbnailRenderer: missing index buffer for mesh");

        GRIRenderPassInfo pass_info;
        pass_info.colour_targets[0].render_target = req.output_rt;
        pass_info.colour_targets[0].load_action   = GRILoadAction::Clear;
        pass_info.colour_targets[0].store_action  = GRIStoreAction::Store;
        pass_info.colour_targets[0].clear_value   = {0.18f, 0.18f, 0.20f, 1.0f};
        pass_info.num_explicit_colour_targets     = 1;
        pass_info.depth_stencil_target.depth_stencil_target =
            depth_buffer(req.output_rt->get_width(), req.output_rt->get_height());

        cmd.begin_render_pass(pass_info);
        const EnvironmentMaps environment = Renderer::get_global_cache().get_default_environment();
        Renderer::draw_sky(cmd, m_uniform_alloc, environment,
                           make_thumbnail_sky_camera(req.bounds_center, req.bounds_radius), true);
        ShaderBinder binder(cmd, *req.material->get_pipeline_entry());
        binder.uniform_buffer("g_frame", fu_alloc.buffer, fu_alloc.offset);
        Renderer::bind_ibl(binder, environment);
        bind_lights(binder, upload_lights(m_uniform_alloc, make_thumbnail_lights()));

        GRIBuffer* params = req.params                          ? req.params.get()
                            : req.material->get_params_buffer() ? req.material->get_params_buffer()
                                                                : Renderer::get_default_material_params();
        binder.uniform_buffer("g_material", params);

        binder.storage_buffer("g_instances", m_identity_instance_buf.get());
        binder.storage_buffer("g_visible_indices", m_zero_visible_buf.get());
        cmd.set_vertex_buffer(vb);
        cmd.set_index_buffer(ib, idx_fmt);
        cmd.draw_indexed_primitives(index_count, 0, 0);
        cmd.end_render_pass();

        if ((index + 1) % k_batch_size == 0 || index + 1 == m_queue.size())
        {
            m_uniform_alloc.end_frame();
            cmd.end_frame();
            RenderSystem::submit();
        }
    }
    // The recorded commands hold raw pointers into the requests until here.
    m_queue.clear();
}

} // namespace Ignis
