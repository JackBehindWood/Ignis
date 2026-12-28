#pragma once

#include "RenderScene.h"
#include "Ignis/Rendering/Shadows/Shadows.h"
#include "Ignis/Rendering/Core/FrameUniformAllocator.h"
#include "Ignis/Rendering/GRI/GRICommandList.h"
#include "Ignis/Rendering/GRI/GRIDefinitions.h"
#include "Ignis/Rendering/Resources/Material.h"
#include "Ignis/Rendering/RenderGraph/RGResource.h"

namespace Ignis
{
class RGBuilder;

struct SceneRenderHandles
{
    RGTextureHandle color;
    RGTextureHandle depth;
};

struct DrawBatch
{
    DrawIndexedArguments args;
    const RenderMesh*    mesh;
    GRIPipelineState*    pso;
    const Material*      material;
    uint16_t             buffer_id;
    uint16_t             pso_id;
    uint16_t             material_id;
    bool                 mirrored;
};

// The batches of one shadow view and the frame data it is drawn with.
struct ShadowDraw
{
    ShadowView                        view;
    FrameUniformAllocator::Allocation frame;
    uint32_t                          first_batch = 0;
    uint32_t                          batch_count = 0;
};

class SceneRenderer
{
public:
    SceneRenderHandles render_scene(const RenderScene&, RGBuilder&);
    // Resolves and develops the scene; returns the display image and the single-sample depth for overlays.
    SceneRenderHandles render_tonemap(const SceneRenderHandles& scene, RGBuilder&);

    void resize(uint32_t w, uint32_t h);

    void set_debug_mode(uint32_t mode)
    {
        m_debug_mode = mode;
    }
    uint32_t get_debug_mode() const
    {
        return m_debug_mode;
    }

    GRITexture2D* get_color_rt() const
    {
        return m_color_rt.get();
    }
    GRITexture2D* get_ldr_rt() const
    {
        return m_ldr_rt.get();
    }
    GRITexture2D* get_depth_rt() const
    {
        return m_depth_rt.get();
    }

private:
    void build_commands(const RenderScene&);
    void ensure_gpu_buffers();
    void build_shadow_commands(const RenderScene&, Vector<uint32_t>& visible_indices);
    void add_shadow_pass(RGBuilder&, RGTextureHandle atlas, bool cascade, RGBufferHandle indices, RGBufferHandle args);

    static constexpr uint32_t k_entity_buffer_slot   = static_cast<uint32_t>(DefaultBindings::InstanceData);
    static constexpr uint32_t k_instance_buffer_slot = static_cast<uint32_t>(DefaultBindings::VisibleIndices);

    Vector<DrawBatch>  m_depth_batches;
    Vector<DrawBatch>  m_fwd_batches;
    Vector<DrawBatch>  m_shadow_batches;
    Vector<ShadowDraw> m_shadow_draws;

    GRITexture2DPtr m_cascade_atlas;
    GRITexture2DPtr m_local_atlas;

    // Rewritten every frame, so each frame in flight has its own set; sized by the constants in RenderScene.h.
    struct FrameBuffers
    {
        GRIBufferPtr cull_input;       // GPUCullInstance[k_max_instances]
        GRIBufferPtr visible_indices;  // uint32_t[k_max_view_instances]
        GRIBufferPtr gpu_cull_visible; // uint32_t[k_max_instances*2], GPU cull scratch
        GRIBufferPtr atomic_counter;   // uint32_t[1]
        GRIBufferPtr draw_args;        // DrawIndexedArguments[k_max_view_batches]
        GRIBufferPtr cull_constants;   // GPUCullConstants
        GRIBufferPtr entity_data;      // GPUInstanceData[k_max_instances]
    };

    FrameBuffers& frame_buffers()
    {
        return m_frame_buffers[m_frame_index];
    }

    FrameBuffers m_frame_buffers[k_frames_in_flight];
    uint32_t     m_frame_index = 0;

    GRITexture2DPtr m_color_rt;
    GRITexture2DPtr m_ldr_rt;
    GRITexture2DPtr m_depth_rt;
    GRITexture2DPtr m_resolved_depth_rt; // only when multisampled
    uint32_t        m_samples    = 1;
    uint32_t        m_rt_width   = 0;
    uint32_t        m_rt_height  = 0;
    uint32_t        m_debug_mode = 0;
    float           m_exposure   = 0.0f;
};

} // namespace Ignis
