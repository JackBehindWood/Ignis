#include "igpch.h"
#include "LightClusterPass.h"
#include "Ignis/Rendering/Core/Renderer.h"
#include "Ignis/Rendering/Core/ShaderBinder.h"
#include "Ignis/Rendering/RenderGraph/RGBuilder.h"

namespace Ignis
{

namespace
{

// The first perspective slice reaches this far, so the ones after it are not spent on the air before the lens.
constexpr float k_first_slice_end = 1.0f;

struct GPUClusterConstants
{
    Math::Mat4f view;
    float       projection[4];
    float       params[4];
    uint32_t    first_light;
    uint32_t    light_count;
    uint32_t    _pad[2];
};

} // namespace

void prepare_light_clusters(ViewState& state, const CameraData& camera, GPUFrameData& frame, bool clustered)
{
    // Read by more than the clusters, so set for every view.
    frame.cluster_depth_plane = {camera.view.m[2], camera.view.m[6], camera.view.m[10], camera.view.m[14]};
    state.clustered           = false;
    const bool has_pipeline   = Renderer::get_global_cache().get_light_cluster_pipeline() != nullptr;
    if (!has_pipeline && frame.num_punctual_lights > k_max_lights_per_cluster)
    {
        // Every pixel would loop over all of them, long enough for the GPU to give up on the frame.
        IG_CORE_WARN("SceneRenderer: no light cluster shader, only {} lights are lit", k_max_lights_per_cluster);
        frame.num_punctual_lights = k_max_lights_per_cluster;
    }
    if (!clustered || !has_pipeline || frame.num_punctual_lights == 0)
    {
        return;
    }
    state.clustered = true;

    const Math::Mat4f& view         = camera.view;
    const Math::Mat4f& projection   = camera.projection;
    const bool         orthographic = projection.m[15] != 0.0f;

    float nearest  = std::numeric_limits<float>::max();
    float furthest = std::numeric_limits<float>::lowest();
    for (uint32_t i = 0; i < frame.num_punctual_lights; ++i)
    {
        const GPULightData& light = state.light_data[frame.num_directional_lights + i];
        const Math::Vec3f&  p     = light.position;
        const float         depth = view.m[2] * p.x + view.m[6] * p.y + view.m[10] * p.z + view.m[14];
        nearest                   = Math::min(nearest, depth - light.radius);
        furthest                  = Math::max(furthest, depth + light.radius);
    }

    float* params = frame.cluster_params;
    if (orthographic)
    {
        params[0] = nearest;
        params[1] = k_cluster_slices / Math::max(furthest - nearest, 1e-3f);
    }
    else
    {
        const float far_z = Math::max(furthest, 2.0f * k_first_slice_end);
        params[0]         = k_first_slice_end;
        params[1]         = (k_cluster_slices - 1) / Math::log(far_z / k_first_slice_end);
    }
    params[2] = 1.0f;
    params[3] = orthographic ? 1.0f : 0.0f;

    GPUClusterConstants constants{};
    constants.view          = view;
    constants.projection[0] = projection.m[0];
    constants.projection[1] = projection.m[5];
    constants.projection[2] = orthographic ? projection.m[12] : projection.m[8];
    constants.projection[3] = orthographic ? projection.m[13] : projection.m[9];
    std::copy_n(params, 4, constants.params);
    constants.first_light   = frame.num_directional_lights;
    constants.light_count   = frame.num_punctual_lights;
    state.cluster_constants = Renderer::get_frame_allocator().allocate(&constants, sizeof(constants));
}

RGBufferHandle add_light_cluster_pass(SceneView& view, RGBuilder& builder)
{
    ViewState& state = view.state();
    if (!state.clustered)
    {
        return {};
    }

    const RGBufferHandle clusters = builder.create_buffer(
        "light_clusters",
        {k_cluster_count * k_cluster_stride * static_cast<uint32_t>(sizeof(uint32_t)), GRIBufferUsage::StorageBuffer});
    builder.write_storage_buffer(clusters);
    builder.add_compute_pass("LightClusters",
                             [&state, pipeline = Renderer::get_global_cache().get_light_cluster_pipeline(),
                              clusters](const RGResources& resources, GRICommandList& cmd)
                             {
                                 ShaderBinder binder(cmd, *pipeline);
                                 binder.uniform_buffer("g_clusters", state.cluster_constants.buffer,
                                                       state.cluster_constants.offset);
                                 binder.storage_buffer("g_lights", state.lights.buffer, state.lights.offset);
                                 binder.storage_buffer("g_cluster_output", resources.get(clusters));
                                 cmd.dispatch((k_cluster_count + 63u) / 64u, 1, 1);
                             });
    return clusters;
}

} // namespace Ignis
