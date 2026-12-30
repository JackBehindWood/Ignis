#pragma once

#include "Ignis/Rendering/Modules/RenderModule.h"
#include "Ignis/Rendering/Sky/Atmosphere.h"
#include "Ignis/Rendering/Pipeline/RenderScene.h"
#include "Ignis/Rendering/ShadowMaps/Shadows.h"
#include "Ignis/Rendering/ShadowMaps/ShadowCache.h"
#include "Ignis/Rendering/Core/FrameUniformAllocator.h"
#include "Ignis/Rendering/PostProcess/DevelopSettings.h"
#include "Ignis/Rendering/PostProcess/PostSettings.h"
#include "Ignis/Rendering/ScreenSpace/ScreenEffectSettings.h"
#include "Ignis/Rendering/GRI/GRIResource.h"
#include "Ignis/Rendering/Resources/Material.h"
#include "Ignis/Rendering/RenderGraph/RGHistory.h"
#include "Ignis/Rendering/RenderGraph/RGBlackboard.h"

namespace Ignis
{

// A draw of the motion pass: an opaque one that moved, or a blended one.
struct MotionDraw
{
    const PipelineEntry* pipeline;
    const Material*      material;
    MeshSlot             slot;
    bool                 mirrored;
};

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
    bool                              cached      = false; // the tile already holds what this would draw
    bool                              cacheable   = true;
    uint64_t                          hash        = 0;
};

// What the passes of one view share: its targets, its buffers and this frame's draw lists.
// The meter's last histogram and what it decided, for showing.
struct ExposureStats
{
    static constexpr uint32_t k_bins = 256; // Exposure.hlsl's

    bool                 valid   = false;
    float                ev100   = 0.0f; // the one in use, before compensation
    float                metered = 0.0f;
    Array<float, k_bins> histogram{};
};

// What a denoised signal keeps between frames, at the resolution it was traced.
struct DenoiserHistory
{
    RGHistoryTexture signal;
    RGHistoryTexture fast;   // the last few frames' mean, which bounds the long one
    RGHistoryTexture bounce; // the bounced light, filtered beside the signal
    RGHistoryTexture fast_bounce;
    RGHistoryTexture meta;                // normal, view depth and frames gathered
    float            pre_exposure = 1.0f; // the one the light in them was stored at

    void invalidate()
    {
        signal.invalidate();
        fast.invalidate();
        bounce.invalidate();
        fast_bounce.invalidate();
        meta.invalidate();
    }
};

struct ViewState
{
    UnorderedMap<const RenderModule*, UniquePtr<ModuleViewState>> module_states;

    // The module's own state for this view, made on first use.
    template <typename State>
    State& state_of(const RenderModule& module)
    {
        UniquePtr<ModuleViewState>& slot = module_states[&module];
        if (!slot)
        {
            slot = create_unique<State>();
        }
        return static_cast<State&>(*slot);
    }
    RGBlackboard blackboard; // what this view's passes and modules hand on

    // Rewritten every frame, so each frame in flight has its own set; sized by the constants in RenderScene.h.
    struct FrameBuffers
    {
        GRIBufferPtr cull_input;        // GPUCullInstance[k_max_instances]
        GRIBufferPtr visible_indices;   // uint32_t[k_max_view_instances]
        GRIBufferPtr gpu_cull_visible;  // uint32_t[k_max_instances*2], GPU cull scratch
        GRIBufferPtr atomic_counter;    // uint32_t[1]
        GRIBufferPtr draw_args;         // DrawIndexedArguments[k_max_view_batches]
        GRIBufferPtr cull_constants;    // GPUCullConstants
        GRIBufferPtr entity_data;       // GPUInstanceData[k_max_instances]
        GRIBufferPtr lights;            // GPULightData, directional then punctual
        GRIBufferPtr motion;            // GPUMotionInstance, one per motion draw
        GRIBufferPtr exposure_readback; // the exposure the GPU reached, for a later frame's pre-exposure
    };

    FrameBuffers& frame_buffers()
    {
        return buffers[frame_index];
    }

    FrameBuffers                      buffers[k_frames_in_flight];
    uint32_t                          frame_index = 0;
    FrameUniformAllocator::Allocation frame{};
    FrameUniformAllocator::Allocation overlay_frame{}; // the same without jitter
    Math::Vec2f                       jitter;          // of this frame, in normalised device coordinates
    uint32_t                          jitter_frame = 0;
    bool                              temporal     = false; // this frame accumulates
    Math::Mat4f                       previous_view_projection;
    Math::Vec4f                       previous_depth_plane;
    uint64_t                          scene_revision = 0;
    // Whether what earlier frames left can be carried on from, and how many frames ago it last could not.
    bool                    history_valid      = false;
    uint32_t                noise_frame        = 0;
    bool                    history_stale      = true; // the targets were reallocated
    uint32_t                history_cuts       = 0;
    uint64_t                history_revision   = 0;
    uint32_t                history_generation = 0;
    Vector<MotionDraw>      motion_draws;
    SharedPtr<GRITexture2D> overlay_depth_rt; // unjittered, for what draws over an accumulated frame
    GRITexture2DPtr         velocity_rt;      // uv motion, the previous view depth, written
    GRITexture2DPtr         reactive_rt;
    bool                    screen = false;
    ScreenEffectSettings    screen_settings;
    GRITexture2DPtr         screen_normal_rt; // normal and roughness as the G-buffer packs them
    GRITexture2DPtr         screen_depth_rt;  // one sample of a multisampled depth
    DenoiserHistory         ambient_history;
    DenoiserHistory         reflection_history;
    GRITexture2DPtr         screen_specular_rt;

    GRITexture2DPtr screen_indirect_rt;
    GRITexture2DPtr screen_bent_rt;
    GRITexture2DPtr screen_view_depth_rt;
    GRITexture2DPtr depth_pyramid_rt;  // closest depth of each area
    GRITexture2DPtr colour_pyramid_rt; // last frame's lit colour and its means

    RGHistoryTexture                  color_history; // linear colour, frames accumulated
    RGHistoryTexture                  fog_history;   // the froxels' light and extinction
    float                             fog_history_pre_exposure = 1.0f;
    float                             fog_history_reach        = 0.0f;
    RGHistoryTexture                  depth_history; // view depth
    uint32_t                          debug_mode = 0;
    FrameUniformAllocator::Allocation lights{};
    Vector<GPULightData>              light_data; // this view's copy, with its shadow indices
    ShadowAtlas                       shadow_atlas;
    ShadowCache                       shadow_cache;
    GRITexture2DPtr                   shadow_cascade_rt; // both kept from frame to frame, for their cached tiles
    GRITexture2DPtr                   shadow_local_rt;
    FrameUniformAllocator::Allocation shadow_views{}; // GPUShadowView, the cascades first
    bool                              clustered = false;
    FrameUniformAllocator::Allocation cluster_constants{};

    Vector<DrawBatch>  depth_batches;
    Vector<DrawBatch>  fwd_batches;
    Vector<DrawBatch>  shadow_batches;
    Vector<ShadowDraw> shadow_draws;

    GRITexture2DPtr color_rt;
    GRITexture2DPtr ldr_rt;
    GRITexture2DPtr depth_rt;
    GRITexture2DPtr resolved_depth_rt; // only when multisampled
    uint32_t        samples              = 1;
    uint32_t        width                = 0;
    uint32_t        height               = 0;
    float           pre_exposure         = 1.0f; // this frame's; develop.exposure is what remains to be applied
    float           history_pre_exposure = 1.0f; // the one the temporal history holds
    Math::Vec3f     sky_scale            = {1.0f, 1.0f, 1.0f};
    GPUFog          fog{}; // all zero without fog
    DevelopSettings develop;
    PostSettings    post;
    ExposureStats   exposure_stats;
    GRITexture2DPtr colour_lut;
    GRIBufferPtr    exposure;  // of an adapting view, carried from frame to frame
    GRIBufferPtr    histogram; // cleared by the pass that reads it
    bool            adapting          = false;
    bool            exposure_snaps    = false;
    uint32_t        cuts              = 0; // camera cuts so far
    uint32_t        exposure_cuts     = 0;
    uint64_t        exposure_revision = 0;
};

} // namespace Ignis
