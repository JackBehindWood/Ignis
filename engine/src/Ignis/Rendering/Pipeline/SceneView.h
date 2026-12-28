#pragma once

#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/Shadows/Shadows.h"
#include "Ignis/Rendering/Core/FrameUniformAllocator.h"
#include "Ignis/Rendering/GRI/GRIResource.h"
#include "Ignis/Rendering/Resources/Material.h"

namespace Ignis
{
class ShaderBinder;

struct DrawBatch
{
    DrawIndexedArguments args;
    const RenderMesh*    mesh;
    const PipelineEntry* pipeline;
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

// Everything that differs per view or lives across its frames. A view is rendered at most once per frame.
class SceneView
{
public:
    void resize(uint32_t w, uint32_t h);

    // The developed display image.
    GRITexture2D* get_output() const
    {
        return m_ldr_rt.get();
    }
    // Binds the frame data of the last render, for passes drawn over it.
    void bind_frame(ShaderBinder& binder) const;

    uint32_t debug_mode = 0;

private:
    friend class SceneRenderer;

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

    FrameBuffers                      m_frame_buffers[k_frames_in_flight];
    uint32_t                          m_frame_index = 0;
    FrameUniformAllocator::Allocation m_frame{};
    FrameUniformAllocator::Allocation m_lights{};
    Vector<GPULightData>              m_light_data; // this view's copy, with its shadow indices

    Vector<DrawBatch>  m_depth_batches;
    Vector<DrawBatch>  m_fwd_batches;
    Vector<DrawBatch>  m_shadow_batches;
    Vector<ShadowDraw> m_shadow_draws;

    GRITexture2DPtr m_color_rt;
    GRITexture2DPtr m_ldr_rt;
    GRITexture2DPtr m_depth_rt;
    GRITexture2DPtr m_resolved_depth_rt; // only when multisampled
    uint32_t        m_samples   = 1;
    uint32_t        m_rt_width  = 0;
    uint32_t        m_rt_height = 0;
    float           m_exposure  = 0.0f;
};
} // namespace Ignis
